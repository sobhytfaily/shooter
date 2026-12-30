# The first seconds after a click on PLAY

Steam starts `Shooter.exe`, a small starter from the engine; the game itself is the second program it starts.
The engine opens the game's window late, and that window is black until the menu is loaded. Before it there was only a small splash that Steam does not
take for a game window: on a handheld in full screen mode Steam showed "Resume" for as long as that took.

- `Source/Shooter/Game/StartWindow.cpp`: a real window over the whole screen, black with the logo (`Content/Splash/Splash.bmp`), about half a second after
  the start. It stays in front of the game's still black window and goes when the game has drawn four pictures. It steps back for other programs and for messages.
  Who plays in a window keeps the small splash. Packaged game only.
- `Plugins/StreamlineCore` (not in git): NVIDIA's Streamline is not started on other cards; it took 5 to 7 seconds here (`StreamlineD3D12RHI.cpp`, StartupModule).
- Tests: `-StartWindow` (also in an `-unattended` run), `-slskip` (as if there were no NVIDIA card).

Measured on 2026-12-29, first menu picture, our PC: before 7.8 to 8.4 s; with an NVIDIA card 8.7 s with the logo from 0.5 s on; without NVIDIA's part 5.5 s, logo from 0.3 s on.
Not measured on a handheld yet.
