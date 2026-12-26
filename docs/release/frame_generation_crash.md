# Crash with frame generation when another window takes the screen

**What the player saw:** exclusive full screen, NVIDIA frame generation on, a call or a message window comes to the front, the game ends with
`Streamline/DLSSG present failed ... StreamlineD3D12RHI.cpp ... DXGI_ERROR_INVALID_CALL`.

**Cause:** frame generation shows its pictures from a thread of NVIDIA's own. When Windows takes exclusive full screen away, the few pictures that
thread still has cannot be shown any more: Windows answers INVALID_CALL until the swap chain has its new size. The engine forgives this for its own
pictures, the plugin treated it as fatal. The plugin does switch frame generation off without focus, but too late for the pictures already on their way.

**Fix, two parts:**

1. The game (`Source/Shooter/HUD/UpscalingSettings.cpp`, `RestFrameGen`) lets frame generation rest, NVIDIA's and AMD's, whenever the window loses or gets
   the focus, is minimised, or changes size or mode. It comes back 1.5 s later, and only once the window is in front. A change of window mode or
   resolution in the settings switches it off first and changes the window 0.15 s later.
2. The plugin (`Plugins/StreamlineCore/.../StreamlineD3D12RHI.cpp`, `APIErrorHandler`) skips the picture for errors that pass, logs one line, switches
   frame generation off and counts up `r.Streamline.DLSSG.PresentErrors`. The game sees the counter and tries again after 5 s; after three times in one
   session it stays off until the player switches it on again. A lost graphics card is still fatal, as before.

The plugins are not in git: the change is in `dlssg_present_fix.patch` next to this file. Put it in again after an update of the plugin.

The full screen setting is now borderless by default (`HUD/DisplaySettings.cpp`), where other windows can come to the front without taking the screen
away. Whoever chose exclusive full screen keeps it.

**Not tried yet:** the real thing, a window popping up over exclusive full screen with frame generation on. It needs a real screen and an RTX 40 or newer.
