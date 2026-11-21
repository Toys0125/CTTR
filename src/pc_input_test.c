#include <windows.h>
#include <xinput.h>
#include <stdio.h>
static XINPUT_STATE samples[4];
#define sample samples[0]
static unsigned connected=15, polled;
static DWORD WINAPI test_get_state(DWORD port, XINPUT_STATE *out)
{
    polled=port;
    if (port>=4 || !(connected&(1u<<port))) return ERROR_DEVICE_NOT_CONNECTED;
    *out = samples[port];
    return ERROR_SUCCESS;
}
#define XInputGetState test_get_state
#include "xinput_device.c"

static int failures;
#define CHECK(condition) do { if (!(condition)) { fprintf(stderr, "line %d failed\n", __LINE__); failures++; } } while (0)

int main(void)
{
    XBOX_INPUT_STATE output;
    _putenv_s("RECOMP_KEYBOARD", "0");
    _putenv_s("RECOMP_MKB", "0");
    _putenv_s("RECOMP_LEFT_DEADZONE", "0");
    _putenv_s("RECOMP_RIGHT_DEADZONE", "0");
    _putenv_s("RECOMP_INVERT_CAMERA_Y", "0");
    sample.Gamepad.sThumbLX = -32768;
    sample.Gamepad.sThumbRY = -32768;
    xbox_InputInit();
    CHECK(xbox_InputGetState(0, &output) == ERROR_SUCCESS);
    CHECK(output.Gamepad.sThumbLX == -32768);
    CHECK(output.Gamepad.sThumbRY == -32768);
    _putenv_s("RECOMP_INVERT_CAMERA_Y", "1");
    xbox_InputInit();
    xbox_InputGetState(0, &output);
    CHECK(output.Gamepad.sThumbRY == 32767);
    _putenv_s("RECOMP_LEFT_DEADZONE", "20");
    _putenv_s("RECOMP_RIGHT_DEADZONE", "10");
    sample.Gamepad.sThumbLX = 5000;
    sample.Gamepad.sThumbLY = 0;
    sample.Gamepad.sThumbRX = 1000;
    sample.Gamepad.sThumbRY = 1000;
    xbox_InputInit();
    xbox_InputGetState(0, &output);
    CHECK(output.Gamepad.sThumbLX == 0 && output.Gamepad.sThumbLY == 0);
    CHECK(output.Gamepad.sThumbRX == 0 && output.Gamepad.sThumbRY == 0);
    sample.Gamepad.sThumbLX = 32767;
    sample.Gamepad.sThumbRX = 16000;
    sample.Gamepad.sThumbRY = 16000;
    xbox_InputGetState(0, &output);
    CHECK(output.Gamepad.sThumbLX >= 32766);
    CHECK(output.Gamepad.sThumbRX > 0 && output.Gamepad.sThumbRX < 16000);
    CHECK(output.Gamepad.sThumbRY == -output.Gamepad.sThumbRX);
    sample.Gamepad.sThumbLX = sample.Gamepad.sThumbLY = -32768;
    xbox_InputGetState(0, &output);
    CHECK(output.Gamepad.sThumbLX < 0 && output.Gamepad.sThumbLX == output.Gamepad.sThumbLY);
    /* Applying controls in the menu takes effect on the next poll. */
    xbox_InputConfigure(0,0,0,0);
    sample.Gamepad.sThumbRY=-32768;
    xbox_InputGetState(0,&output);
    CHECK(output.Gamepad.sThumbLX==-32768 && output.Gamepad.sThumbRY==-32768);
    xbox_InputConfigure(20,10,1,0);
    sample.Gamepad.sThumbLX=1000;
    sample.Gamepad.sThumbLY=0;
    xbox_InputGetState(0,&output);
    CHECK(output.Gamepad.sThumbLX==0 && output.Gamepad.sThumbRY>0);
    xbox_InputConfigure(0,0,0,0);
    for (unsigned port=0;port<4;port++) {
        samples[port].dwPacketNumber=100+port;
        samples[port].Gamepad.wButtons=(WORD)(XINPUT_GAMEPAD_A<<port);
        samples[port].Gamepad.sThumbLX=(SHORT)(1000+port*3000);
        samples[port].Gamepad.bRightTrigger=(BYTE)(40+port*50);
    }
    for (unsigned port=0;port<4;port++) {
        CHECK(xbox_InputGetState(port,&output)==ERROR_SUCCESS && polled==port);
        CHECK(output.dwPacketNumber==100+port);
        CHECK(output.Gamepad.bAnalogButtons[port]==255);
        CHECK(output.Gamepad.sThumbLX==1000+port*3000);
        CHECK(output.Gamepad.bAnalogButtons[XBOX_BUTTON_RTRIGGER]==40+port*50);
    }
    connected&=~4u;
    CHECK(xbox_InputGetState(2,&output)==ERROR_DEVICE_NOT_CONNECTED);
    CHECK(xbox_InputGetState(1,&output)==ERROR_SUCCESS && output.dwPacketNumber==101);
    connected=0;
    xbox_InputConfigure(0,0,0,1);
    xbox_InputKeySet('Z',1);
    CHECK(xbox_InputGetState(0,&output)==ERROR_SUCCESS && output.Gamepad.bAnalogButtons[XBOX_BUTTON_A]==255);
    for (unsigned port=1;port<4;port++) CHECK(xbox_InputGetState(port,&output)==ERROR_DEVICE_NOT_CONNECTED);
    xbox_InputKeysClear();
    printf("PC controller settings regression %s\n", failures ? "FAILED" : "passed");
    return failures != 0;
}
