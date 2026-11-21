/* Stack sampler; only --complete-dsp-boot permits a bounded device-DMA repair. */
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <tlhelp32.h>
#include <dbghelp.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../../xboxrecomp/src/apu/apu_state.h"

enum { PROFILE_THREADS = 128, PROFILE_SYMBOLS = 256, PROFILE_DEPTH = 24 };
typedef struct { char path[768]; unsigned count; } ProfileSyncPath;
static ProfileSyncPath sync_paths[32];
static unsigned sync_path_count;
typedef struct {
    DWORD64 address;
    char name[128];
    unsigned top, inclusive;
} ProfileSymbol;
typedef struct {
    DWORD id;
    HANDLE handle;
    ULONGLONG initial_cpu, final_cpu;
    ULONGLONG suspended_ticks, max_suspended_ticks;
    unsigned samples, failures, symbol_count;
    ProfileSymbol symbols[PROFILE_SYMBOLS];
} ProfileThread;

static ULONGLONG thread_cpu(HANDLE thread)
{
    FILETIME creation, exit, kernel, user;
    ULARGE_INTEGER k, u;
    if (!GetThreadTimes(thread, &creation, &exit, &kernel, &user)) return 0;
    k.LowPart = kernel.dwLowDateTime; k.HighPart = kernel.dwHighDateTime;
    u.LowPart = user.dwLowDateTime; u.HighPart = user.dwHighDateTime;
    return k.QuadPart + u.QuadPart;
}

/* Stack walking may fail on a fiber boundary or incomplete unwind data.
 * A failed capture must never leave a game thread suspended. DbgHelp is
 * warmed before profiling, and name resolution happens after this returns. */
static unsigned capture_stack(HANDLE process, HANDLE thread, DWORD64 *pcs,
                              ULONGLONG *suspended_ticks)
{
    unsigned count = 0;
    LARGE_INTEGER start, end;
    QueryPerformanceCounter(&start);
    *suspended_ticks = 0;
    if (SuspendThread(thread) == (DWORD)-1) return 0;
    __try {
        CONTEXT context;
        STACKFRAME64 frame;
        memset(&context, 0, sizeof(context));
        context.ContextFlags = CONTEXT_FULL;
        if (GetThreadContext(thread, &context)) {
            memset(&frame, 0, sizeof(frame));
            frame.AddrPC.Offset = context.Rip; frame.AddrPC.Mode = AddrModeFlat;
            frame.AddrStack.Offset = context.Rsp; frame.AddrStack.Mode = AddrModeFlat;
            frame.AddrFrame.Offset = context.Rbp; frame.AddrFrame.Mode = AddrModeFlat;
            pcs[count++] = context.Rip;
            for (unsigned walk = 0; walk < PROFILE_DEPTH && count < PROFILE_DEPTH; walk++) {
                if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, process, thread, &frame,
                                 &context, NULL, SymFunctionTableAccess64,
                                 SymGetModuleBase64, NULL) || !frame.AddrPC.Offset)
                    break;
                if (frame.AddrPC.Offset != pcs[count - 1])
                    pcs[count++] = frame.AddrPC.Offset;
            }
        }
    } __finally {
        ResumeThread(thread);
        QueryPerformanceCounter(&end);
        *suspended_ticks = end.QuadPart - start.QuadPart;
    }
    return count;
}

static ProfileSymbol *profile_symbol(HANDLE process, ProfileThread *thread, DWORD64 pc)
{
    char storage[sizeof(SYMBOL_INFO) + MAX_SYM_NAME];
    SYMBOL_INFO *symbol = (SYMBOL_INFO *)storage;
    DWORD64 displacement = 0, address = pc;
    const char *name = "<unknown>";
    memset(storage, 0, sizeof(storage));
    symbol->SizeOfStruct = sizeof(*symbol); symbol->MaxNameLen = MAX_SYM_NAME;
    if (SymFromAddr(process, pc, &displacement, symbol)) {
        address = symbol->Address;
        name = symbol->Name;
    }
    for (unsigned i = 0; i < thread->symbol_count; i++)
        if (thread->symbols[i].address == address) return &thread->symbols[i];
    if (thread->symbol_count == PROFILE_SYMBOLS) return NULL;
    ProfileSymbol *result = &thread->symbols[thread->symbol_count++];
    result->address = address;
    strncpy_s(result->name, sizeof(result->name), name, _TRUNCATE);
    return result;
}

static void discover_threads(DWORD pid, ProfileThread *threads, unsigned *count)
{
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 entry = { sizeof(entry) };
    if (Thread32First(snapshot, &entry)) do {
        unsigned i;
        HANDLE handle;
        if (entry.th32OwnerProcessID != pid) continue;
        for (i = 0; i < *count; i++) if (threads[i].id == entry.th32ThreadID) break;
        if (i != *count || *count == PROFILE_THREADS) continue;
        handle = OpenThread(THREAD_GET_CONTEXT | THREAD_SUSPEND_RESUME |
                            THREAD_QUERY_INFORMATION, FALSE, entry.th32ThreadID);
        if (!handle) continue;
        threads[*count].id = entry.th32ThreadID;
        threads[*count].handle = handle;
        threads[*count].initial_cpu = thread_cpu(handle);
        (*count)++;
    } while (Thread32Next(snapshot, &entry));
    CloseHandle(snapshot);
}

static int thread_cpu_order(const void *pa, const void *pb)
{
    const ProfileThread *a = (const ProfileThread *)pa, *b = (const ProfileThread *)pb;
    ULONGLONG acpu = a->final_cpu - a->initial_cpu, bcpu = b->final_cpu - b->initial_cpu;
    return acpu < bcpu ? 1 : acpu > bcpu ? -1 : 0;
}

static void print_hot_symbols(const ProfileThread *thread, int inclusive)
{
    unsigned used[PROFILE_SYMBOLS] = {0};
    for (unsigned n = 0; n < (inclusive ? 24u : 12u); n++) {
        unsigned best = PROFILE_SYMBOLS, best_count = 0;
        for (unsigned i = 0; i < thread->symbol_count; i++) {
            unsigned count = inclusive ? thread->symbols[i].inclusive : thread->symbols[i].top;
            if (!used[i] && count > best_count) { best = i; best_count = count; }
        }
        if (best == PROFILE_SYMBOLS) break;
        used[best] = 1;
        printf("  %-9s %5u %5.1f%% %s\n", inclusive ? "inclusive" : "top",
               best_count, 100.0 * best_count / thread->samples,
               thread->symbols[best].name);
    }
}

static int profile(HANDLE process, DWORD pid, unsigned seconds, unsigned interval_ms)
{
    ProfileThread *threads = (ProfileThread *)calloc(PROFILE_THREADS, sizeof(*threads));
    unsigned count = 0, sweeps = 0;
    ULONGLONG start, end, discover_at;
    LARGE_INTEGER frequency;
    if (!threads) return 1;
    QueryPerformanceFrequency(&frequency);
    discover_threads(pid, threads, &count);
    start = GetTickCount64(); end = start + seconds * 1000ull; discover_at = start;
    printf("PROFILE pid=%lu seconds=%u interval_ms=%u depth=%u\n", pid, seconds,
           interval_ms, PROFILE_DEPTH);
    while (GetTickCount64() < end) {
        ULONGLONG sweep_start = GetTickCount64();
        if (sweep_start >= discover_at) {
            discover_threads(pid, threads, &count);
            discover_at = sweep_start + 1000;
        }
        for (unsigned t = 0; t < count; t++) {
            ProfileThread *thread = &threads[t];
            DWORD64 pcs[PROFILE_DEPTH], seen[PROFILE_DEPTH];
            ULONGLONG suspended_ticks;
            unsigned depth = capture_stack(process, thread->handle, pcs, &suspended_ticks);
            unsigned seen_count = 0;
            char sync_path[768] = {0};
            int in_sync_path = 0;
            thread->suspended_ticks += suspended_ticks;
            if (suspended_ticks > thread->max_suspended_ticks)
                thread->max_suspended_ticks = suspended_ticks;
            if (!depth) { thread->failures++; continue; }
            thread->samples++;
            for (unsigned i = 0; i < depth; i++) {
                ProfileSymbol *symbol = profile_symbol(process, thread, pcs[i]);
                unsigned j;
                if (!symbol) continue;
                /* Resolve after resuming the thread. Preserve caller edges
                 * for depth readbacks instead of inferring their source from
                 * an aggregate list of inclusive samples. */
                if (!in_sync_path && (!strcmp(symbol->name, "flush_memory_parts") ||
                    (!i && (!strcmp(symbol->name,"ZwWaitForMultipleObjects") ||
                            !strcmp(symbol->name,"NtWaitForSingleObject") || !strcmp(symbol->name,"strchr")))))
                    in_sync_path = 1;
                if (in_sync_path && strlen(sync_path) + strlen(symbol->name) + 5 < sizeof(sync_path)) {
                    if (sync_path[0]) strcat_s(sync_path, sizeof(sync_path), " <- ");
                    strcat_s(sync_path, sizeof(sync_path), symbol->name);
                    if (!strcmp(symbol->name, "nv2a_pb_exec_method") || !strcmp(symbol->name,"draw_impl") ||
                        !strcmp(symbol->name,"raster_batch_native_program")) {
                        IMAGEHLP_LINE64 line = { sizeof(line) };
                        DWORD displacement = 0;
                        if (SymGetLineFromAddr64(process, pcs[i], &displacement, &line)) {
                            char location[48];
                            snprintf(location, sizeof(location), " [source line %lu]", line.LineNumber);
                            strcat_s(sync_path, sizeof(sync_path), location);
                        }
                        if(!strcmp(symbol->name,"nv2a_pb_exec_method"))in_sync_path = 0;
                    }
                }
                if (!i) symbol->top++;
                for (j = 0; j < seen_count; j++) if (seen[j] == symbol->address) break;
                if (j == seen_count) {
                    symbol->inclusive++;
                    seen[seen_count++] = symbol->address;
                }
            }
            if (sync_path[0]) {
                unsigned i;
                for (i = 0; i < sync_path_count; i++)
                    if (!strcmp(sync_paths[i].path, sync_path)) break;
                if (i == sync_path_count && sync_path_count < 32) {
                    strcpy_s(sync_paths[i].path, sizeof(sync_paths[i].path), sync_path);
                    sync_path_count++;
                }
                if (i < 32) sync_paths[i].count++;
            }
        }
        sweeps++;
        ULONGLONG elapsed = GetTickCount64() - sweep_start;
        if (elapsed < interval_ms) Sleep(interval_ms - (DWORD)elapsed);
    }
    for (unsigned i = 0; i < count; i++) {
        threads[i].final_cpu = thread_cpu(threads[i].handle);
        CloseHandle(threads[i].handle);
    }
    qsort(threads, count, sizeof(*threads), thread_cpu_order);
    printf("PROFILE elapsed_ms=%llu sweeps=%u threads=%u\n", GetTickCount64() - start,
           sweeps, count);
    for (unsigned i = 0; i < count; i++) {
        const ProfileThread *thread = &threads[i];
        double cpu_ms = (double)(thread->final_cpu - thread->initial_cpu) / 10000.0;
        printf("THREAD %lu cpu_ms=%.2f samples=%u failed=%u paused_ms=%.2f max_pause_ms=%.3f\n",
               thread->id, cpu_ms, thread->samples, thread->failures,
               1000.0 * thread->suspended_ticks / frequency.QuadPart,
               1000.0 * thread->max_suspended_ticks / frequency.QuadPart);
        if (cpu_ms >= 20.0) {
            print_hot_symbols(thread, 0);
            print_hot_symbols(thread, 1);
        }
    }
    for (unsigned i = 0; i < sync_path_count; i++)
        printf("SYNC_PATH samples=%u %s\n", sync_paths[i].count, sync_paths[i].path);
    free(threads);
    return 0;
}

static void print_symbol(HANDLE process, DWORD64 pc)
{
    char storage[sizeof(SYMBOL_INFO) + MAX_SYM_NAME];
    SYMBOL_INFO *symbol = (SYMBOL_INFO *)storage;
    DWORD64 displacement = 0;
    memset(storage, 0, sizeof(storage));
    symbol->SizeOfStruct = sizeof(*symbol);
    symbol->MaxNameLen = MAX_SYM_NAME;
    if (SymFromAddr(process, pc, &displacement, symbol))
        printf("  %016llX %s+0x%llX\n", pc, symbol->Name, displacement);
    else
        printf("  %016llX\n", pc);
}

int main(int argc, char **argv)
{
    DWORD pid = 0;
    PROCESSENTRY32W process_entry = { sizeof(process_entry) };
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (Process32FirstW(snapshot, &process_entry)) do {
        if (_wcsicmp(process_entry.szExeFile, L"crash_tag_team_racing.exe") == 0 ||
            _wcsicmp(process_entry.szExeFile, L"crash_tag_team_racing.verified-native-30fps.exe") == 0) {
            if (pid) { fprintf(stderr, "Multiple game processes; stop extras first\n"); return 2; }
            pid = process_entry.th32ProcessID;
        }
    } while (Process32NextW(snapshot, &process_entry));
    CloseHandle(snapshot);
    if (!pid) { fprintf(stderr, "Game is not running\n"); return 1; }
    int repair_boot=argc==3&&strcmp(argv[1],"--complete-dsp-boot")==0;
    HANDLE process = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ |
        (repair_boot?(PROCESS_VM_WRITE|PROCESS_VM_OPERATION):0), FALSE, pid);
    if (!process) { fprintf(stderr, "OpenProcess failed: %lu\n", GetLastError()); return 1; }
    int profiling = argc >= 3 && strcmp(argv[1], "--profile") == 0;
    int symbols = argc >= 3 && strcmp(argv[1], "--read-symbols") == 0;
    if(argc==3&&(strcmp(argv[1],"--apu-state")==0||repair_boot)) {
        uintptr_t address=(uintptr_t)_strtoui64(argv[2],NULL,0);
        MCPXAPUState *state=(MCPXAPUState *)malloc(sizeof *state);
        SIZE_T read=0;
        if(!state||!ReadProcessMemory(process,(void *)address,state,sizeof *state,&read)) {
            fprintf(stderr,"APU read failed %lu\n",GetLastError());free(state);CloseHandle(process);return 1;
        }
        printf("APU addr=%p regs_offset=%zu ram=%p samples=%llu\n",(void *)address,offsetof(MCPXAPUState,regs),state->ram_ptr,state->sample_count);
        const unsigned regs[]={NV_PAPU_ISTS,NV_PAPU_IEN,NV_PAPU_FECTL,NV_PAPU_GPSADDR,NV_PAPU_GPSMAXSGE,NV_PAPU_EPSADDR,NV_PAPU_EPSMAXSGE};
        for(unsigned i=0;i<sizeof(regs)/sizeof(regs[0]);i++)printf("APU REG %05X=%08X\n",regs[i],state->regs[regs[i]]);
        if(repair_boot) {
            uint32_t program[2][0x800],previous[2][0x800];
            uintptr_t destinations[2];
            for(unsigned ep=0;ep<2;ep++) {
                unsigned table=state->regs[ep?NV_PAPU_EPSADDR:NV_PAPU_GPSADDR];
                unsigned max=state->regs[ep?NV_PAPU_EPSMAXSGE:NV_PAPU_GPSMAXSGE];
                if(!table||max<1||table>=0x04000000) {fprintf(stderr,"Invalid DSP SGE table\n");return 2;}
                /* This title allocates its DSP scratch and SGE tables as
                 * contiguous memory; the live mapping was verified first. */
                for(unsigned page=0;page<2;page++) {
                    uint32_t physical=0;
                    uintptr_t entry=(uintptr_t)state->ram_ptr+0x80000000u+table+page*8;
                    if(!ReadProcessMemory(process,(void *)entry,&physical,4,&read)||!physical||(physical&4095)||physical>=0x04000000) return 2;
                    uintptr_t source=(uintptr_t)state->ram_ptr+0x80000000u+physical;
                    if(!ReadProcessMemory(process,(void *)source,program[ep]+page*0x400,4096,&read))return 2;
                    printf("DSP %s boot source page %u = %08X\n",ep?"EP":"GP",page,physical);
                }
                for(unsigned i=0;i<0x800;i++)program[ep][i]&=0xFFFFFF;
                destinations[ep]=(uintptr_t)state->ram_ptr+(ep?0xFE850000u:0xFE830000u)+NV_PAPU_GPPMEM;
                if(!ReadProcessMemory(process,(void *)destinations[ep],previous[ep],sizeof previous[ep],&read))return 2;
            }
            FILE *backup=fopen("logs/area-stall-dsp-pram-before.bin","wb");
            if(!backup||fwrite(previous,1,sizeof previous,backup)!=sizeof previous)return 2;
            fclose(backup);
            for(unsigned ep=0;ep<2;ep++) {
                if(!WriteProcessMemory(process,(void *)destinations[ep],program[ep],sizeof program[ep],&read)||read!=sizeof program[ep])return 2;
                uint32_t verify[0x800];
                if(!ReadProcessMemory(process,(void *)destinations[ep],verify,sizeof verify,&read)||memcmp(verify,program[ep],sizeof verify))return 2;
                printf("Completed %s real boot-ROM transfer: 0x800 words; readback verified\n",ep?"EP":"GP");
            }
        }
        free(state);CloseHandle(process);return 0;
    }
    if (argc > 2 && !profiling && !symbols) {
        DWORD64 offset = _strtoui64(argv[1], NULL, 0);
        for (int i = 2; i < argc; i++) {
            DWORD64 guest = _strtoui64(argv[i], NULL, 0);
            DWORD value = 0;
            SIZE_T bytes = 0;
            if (ReadProcessMemory(process, (LPCVOID)(offset + guest), &value, sizeof(value), &bytes))
                printf("GUEST %08llX = %08lX\n", guest, value);
            else
                printf("GUEST %08llX unreadable (%lu)\n", guest, GetLastError());
        }
        CloseHandle(process);
        return 0;
    }
    SymSetOptions(SYMOPT_UNDNAME | SYMOPT_LOAD_LINES |
                  (profiling ? 0 : SYMOPT_DEFERRED_LOADS));
    if (!SymInitialize(process, NULL, TRUE)) {
        fprintf(stderr, "SymInitialize failed: %lu\n", GetLastError()); return 1;
    }
    if (symbols) {
        for(int i=2;i<argc;i++) {
            char storage[sizeof(SYMBOL_INFO)+MAX_SYM_NAME];
            SYMBOL_INFO *symbol=(SYMBOL_INFO *)storage;
            memset(storage,0,sizeof storage);symbol->SizeOfStruct=sizeof *symbol;symbol->MaxNameLen=MAX_SYM_NAME;
            if(!SymFromName(process,argv[i],symbol)){printf("SYMBOL %s unresolved %lu\n",argv[i],GetLastError());continue;}
            unsigned char bytes[256];SIZE_T count=0;
            unsigned size=symbol->Size<sizeof bytes?symbol->Size:sizeof bytes;
            printf("SYMBOL %s at %016llX size %lu\n",argv[i],symbol->Address,symbol->Size);
            if(ReadProcessMemory(process,(void *)symbol->Address,bytes,size,&count))
                for(unsigned n=0;n+4<=count;n+=4){DWORD v;memcpy(&v,bytes+n,4);printf("  +%03X %08lX\n",n,v);}
        }
        SymCleanup(process);CloseHandle(process);return 0;
    }
    if (profiling) {
        unsigned seconds = (unsigned)strtoul(argv[2], NULL, 10);
        unsigned interval_ms = argc >= 4 ? (unsigned)strtoul(argv[3], NULL, 10) : 10;
        int result;
        if (!seconds || seconds > 60 || !interval_ms || interval_ms > 1000) {
            fprintf(stderr, "Use --profile <seconds:1..60> [interval_ms:1..1000]\n");
            SymCleanup(process); CloseHandle(process); return 2;
        }
        result = profile(process, pid, seconds, interval_ms);
        SymCleanup(process); CloseHandle(process); return result;
    }
    THREADENTRY32 entry = { sizeof(entry) };
    snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (Thread32First(snapshot, &entry)) do {
        if (entry.th32OwnerProcessID != pid) continue;
        HANDLE thread = OpenThread(THREAD_GET_CONTEXT | THREAD_SUSPEND_RESUME | THREAD_QUERY_INFORMATION,
                                   FALSE, entry.th32ThreadID);
        if (!thread) continue;
        if (SuspendThread(thread) == (DWORD)-1) { CloseHandle(thread); continue; }
        CONTEXT context;
        memset(&context, 0, sizeof(context));
        context.ContextFlags = CONTEXT_FULL;
        if (GetThreadContext(thread, &context)) {
            STACKFRAME64 frame;
            memset(&frame, 0, sizeof(frame));
            frame.AddrPC.Offset = context.Rip;
            frame.AddrPC.Mode = AddrModeFlat;
            frame.AddrStack.Offset = context.Rsp;
            frame.AddrStack.Mode = AddrModeFlat;
            frame.AddrFrame.Offset = context.Rbp;
            frame.AddrFrame.Mode = AddrModeFlat;
            printf("THREAD %lu\n", entry.th32ThreadID);
            print_symbol(process, context.Rip);
            for (unsigned i = 0; i < 25; i++) {
                if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, process, thread, &frame, &context,
                                 NULL, SymFunctionTableAccess64, SymGetModuleBase64, NULL)) break;
                if (!frame.AddrPC.Offset) break;
                print_symbol(process, frame.AddrPC.Offset);
            }
        }
        ResumeThread(thread);
        CloseHandle(thread);
    } while (Thread32Next(snapshot, &entry));
    CloseHandle(snapshot);
    SymCleanup(process);
    CloseHandle(process);
    return 0;
}
