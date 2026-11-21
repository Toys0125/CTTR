/* Tool-assisted play harness for Crash Tag Team Racing.
 *
 * tas_init() wires the harness into the two seams the runtime offers:
 * the finished gamepad report (usb_gamepad_override) and the completed
 * frame (xbox_frame_flip_hook). Everything else -- scripts, recording,
 * the RNG rig, screenshots, the status file -- hangs off those two.
 *
 * Off unless configured: with no RECOMP_TAS_* variables the harness costs
 * one NULL check per pad report and one integer increment per frame.
 */
#ifndef CTTR_TAS_BRIDGE_H
#define CTTR_TAS_BRIDGE_H

void tas_init(void);

#endif /* CTTR_TAS_BRIDGE_H */
