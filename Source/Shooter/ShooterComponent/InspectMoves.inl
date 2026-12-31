R"IM(
# Looking a gun over, for the eyes of the one who holds it. A development build reads this file again while the game runs.
# look <gun> <name> [how lively]: two for each gun, they take turns, the first one is shown first. A gun without any keeps the older moves (ShooterCharacter.cpp, Inspecting). Times in seconds
#   b time  ahead right up  pitch yaw roll      where the gun is: cm off its hold as the eyes see it, degrees. Turned about the hold: rolled over first (+ its left side comes up),
#                                               then the muzzle up, then to the side (- left). It hangs on springs and arrives a little later
#   h time shape on  palm  fingers  thumbs      the left hand: shape of its fingers, middle of the palm in cm, where fingers and thumb side point. On:
#                                               grip = its hold, gun = the gun's axes (X left, Y barrel, Z up), part = the same and along with the slide, eye = before the eyes (ahead, right, up)
#   r time shape on  palm  fingers  thumbs      the same for the trigger hand, while the left one carries the gun
#   p time cm [degrees]                         how far the slide is pulled back, cm of the gun's own drawing, and how far it is turned about a line along the barrel
#   g time open roll tip                        the trigger hand takes its hold anew: little, ring and middle finger and the thumb open so many degrees, one after the other, and then
#                                               the gun lies turned a little in the hand (about its barrel, about its width)
#   l time open                                 the left hand on its grip the same, its first finger as well
#   m time time                                 a magnifier folded to the side hangs where the left hand has to go: it pushes it up at the first time and flicks it back at the second
#   s time sound volume jolt [from for]         a sound of the hands on this gun (/Game/Sound/Hands: Lift, Turn, Grip, Pat, Rest, Pull, Home ..., where a hand lands it does so .06 s into
#                                               the sound) or one out of the gun's own lists (- for none), and a knock through the gun; from, for: only this part of the sound, seconds
# trigger <gun>: where the three joints of the trigger finger point while it lies beside the gun. part <gun> <bone> [x z [x y z share]]: what is pulled, if it is not Slide_Bone, the line it
# turns about, and the knob a hand holds it at: it goes where the knob goes and turns with it for this share only
# hangs <gun> <bone> <y> <y>: the first bone of a sling (...01, ...02), and how far before the hands it stays, bare and with a grip mounted
# shape: as in HandShapes.inl. Shooter.Test.InspectAt <seconds> holds a look at one moment, -1 lets it go
trigger BP_Glock -0.04 0.99 0.13  -0.03 0.99 0.13  -0.03 0.99 0.13
trigger BP_Pistol 0.09 0.98 0.18  0.13 0.97 0.20  0.13 0.97 0.20
trigger BP_SMG -0.08 0.98 0.16  -0.06 0.98 0.18  -0.07 0.98 0.19
trigger BP_AK 0.04 0.97 0.23  0.06 0.97 0.25  0.06 0.96 0.26
trigger BP_AssualtRifle  0.06 0.99 0.10  0.08 0.99 0.10  0.09 0.99 0.11
trigger BP_shotgun 0.06 0.98 0.18  0.07 0.98 0.19  0.08 0.98 0.19
trigger BP_SniperRifle 0.04 0.98 0.22  0.06 0.97 0.23  0.07 0.97 0.24
trigger BP_LMG -0.28 0.94 0.21  -0.29 0.93 0.21  -0.30 0.93 0.21
trigger BP_GranadeLuncher -0.03 0.96 0.27  -0.00 0.96 0.29  -0.00 0.95 0.30
trigger BP_RocketLuncher 0.13 0.98 0.13  0.15 0.98 0.14  0.15 0.98 0.15
part BP_SMG b_gun_shelleject
part BP_GranadeLuncher Clip_Bone 0 1.9
part BP_SniperRifle Ammo 0 11.8  -4.0 4.9 10.2  0.3
hangs BP_SMG b_gun_rem01 7.7 11.7
# close gun shape down left press ahead: middle, ring and little finger of the trigger hand on the grip while the gun is looked over; how far the hand is from the hold (cm lower on the grip,
# cm nearer to the gun's right side) how far the thumb is pressed on, degrees; cm further ahead. Fitted to the guns' own surface, joint by joint: docs/weapons/grip_fit/README.md; a changed grip needs it anew
shape look_gripsmg curl 0 0 0  59 54 41  74 25 43  72 23 23  fans 0 -11 -7 5  thumb 8.0 3.6 6.7
close BP_SMG look_gripsmg 0.8 0.0 2.5 0.5
shape look_gripak curl 0 0 0  53 77 37  74 55 40  85 27 28  fans 0 2 -3 -4  thumb 8.0 3.6 6.7
close BP_AK look_gripak 0.0 0.4 5.5
shape look_gripassualtrifle curl 0 0 0  43 73 41  56 66 32  83 22 28  fans 0 -3 -10 -5  thumb 8.0 3.6 6.7
close BP_AssualtRifle look_gripassualtrifle 0.8 0.4 4.0
shape look_gripdeserteagle curl 0 0 0  34 62 42  47 49 40  49 28 24  fans 0 -12 -2 -1  thumb 8.0 3.6 6.7
close BP_DesertEagle look_gripdeserteagle 0.8 0.4 -1.5 1.0
shape look_gripdragunov curl 0 0 0  54 66 40  73 41 44  82 16 22  fans 0 -9 -6 -2  thumb 8.0 3.6 6.7
close BP_Dragunov look_gripdragunov 0.0 0.4 2.0
shape look_gripglock curl 0 0 0  49 67 38  64 40 44  69 16 17  fans 0 -10 -2 5  thumb 8.0 3.6 6.7
close BP_Glock look_gripglock 0.4 0.0 2.0
shape look_gripgranadeluncher curl 0 0 0  32 60 38  41 49 40  53 19 28  fans 0 -8 3 -0  thumb 8.0 3.6 6.7
close BP_GranadeLuncher look_gripgranadeluncher 0.8 0.4 2.5
shape look_griplmg curl 0 0 0  44 84 45  65 70 46  71 42 42  fans 0 -7 -9 -3  thumb 8.0 3.6 6.7
close BP_LMG look_griplmg 0.4 0.4 3.0
shape look_grippistol curl 0 0 0  37 60 43  49 50 39  58 29 22  fans 0 -8 4 4  thumb 8.0 3.6 6.7
close BP_Pistol look_grippistol 0.8 0.4 3.0
shape look_gripsniperrifle curl 0 0 0  49 60 37  61 40 44  64 23 26  fans 0 -3 -0 2  thumb 8.0 3.6 6.7
close BP_SniperRifle look_gripsniperrifle 1.2 0.8 5.5
shape look_gripshotgun curl 0 0 0  45 66 39  64 55 36  85 22 24  fans 0 -12 -11 -7  thumb 8.0 3.6 6.7
close BP_shotgun look_gripshotgun 0.4 0.4 5.5
shape look_rest curl 16 24 13  25 32 18  33 40 23  38 44 26  thumb 9.8 4.6 3.4
shape look_ease curl 23 31 18  35 43 25  42 49 29  45 51 31  thumb 9.5 3.9 4.0
shape look_open curl 10 14 8  14 18 10  18 22 12  24 26 14  spread 5 thumb 8.6 6.6 3.0
shape look_pinchopen curl 34 16 10  38 24 15  44 38 22  48 46 27  thumb 9.0 4.4 6.0
shape look_loose curl 28 32 19  34 40 24  40 47 28  46 52 31  thumb 9.0 3.6 4.8
shape look_pinchglock curl 51 8 8  48 18 17  33 60 36  49 75 44  thumb 8.0 3.6 6.7
shape look_pinchpistol curl 44 5 6  45 15 15  50 74 42  55 69 40  thumb 6.4 1.4 8.7
shape look_rackglock curl 51 8 8  48 18 17  33 60 36  20 40 25  thumb 8.0 3.6 6.7
shape look_rackpistol curl 44 5 6  45 15 15  50 74 42  15 40 25  thumb 6.4 1.4 8.7
shape look_knob curl 29 41 25  63 67 40  85 79 46  83 82 48  thumb 11.1 2.4 6.0
shape look_knobopen curl 14 24 15  50 56 33  70 68 40  70 72 42  thumb 10.4 5.0 4.6
shape look_akrack curl 28.6 42 26 48 63 37 59 72 43 64 78 46 thumb 10.4 2.4 5.6
shape look_akfree curl 10 18 11  30 42 25  44 56 33  50 62 37  thumb 8.8 5.6 3.4
shape look_archarge curl 33 60 37 57 77 45 68 83 49 72 88 52 thumb 10.6 3.4 4.9
shape look_arnear curl 20 38 22 48 64 38 60 74 43 66 80 46 thumb 11.4 4.6 3.0
shape look_pat curl 5 9 5  6 10 6  7 12 7  10 14 8  spread 3 thumb 9.0 6.2 2.6
shape look_sgrack curl 45 61 37 54 71 41 58 74 44 64 76 45 thumb 9.7 0.6 4.7
shape look_sgfree curl 14 22 13  26 38 22  36 48 29  42 54 32  thumb 8.8 5.4 2.8
shape look_srpalm curl 7 18 13 7 21 15 17 29 19 23 33 21 thumb 11.2 6.9 1.0
shape look_srbolt curl 31 45 27  45 57 34  54 65 39  60 70 42  thumb 9.5 3.5 5.9
shape look_srnear curl 16 26 16  34 44 26  45 54 32  52 60 36  thumb 9.0 6.2 3.6
shape look_srout curl 6 12 8  16 26 16  20 32 19  24 36 21  spread 3 thumb 8.4 6.8 1.4
shape look_lmrack curl 38 57 36 39 74 43 55 76 44 62 77 46 thumb 9.6 1.4 4.3
shape look_lmnear curl 14 18 12  20 28 17  28 38 23  34 46 28  spread 2 thumb 9.6 6.0 3.6
shape look_gldrum curl 42 20 15  27 35 22  25 48 29  28 45 28  thumb 5.5 5.7 6.5
shape look_glnear curl 14 12 8  12 18 12  14 24 15  16 26 16  spread 2 thumb 7.6 6.6 3.4
shape look_glbrush curl 19 13 10  13 19 14  10 19 13  14 23 16  thumb 9.0 5.6 2.6
shape look_knock curl 30 94 52  32 98 54  36 102 56  42 104 56  thumb 10.4 3.4 5.2

look BP_Glock side
b 0.00  0 0 0  0 0 0
b 0.16  -0.8 0.5 -1.4  -4 2 -6
b 0.66  2.6 -4.2 4.4  57 -63 6
b 1.06  3.3 -5.1 4.0  52 -54 22
b 1.36  3.5 -5.5 4.9  49 -57 34
b 1.62  3.1 -5.8 4.4  46 -60 41
b 2.28  1.0 -4.1 0.8  66 20 -46
b 2.76  0.8 -4.2 1.0  69 27 -61
b 3.38  4.8 -5.2 4.8  50 -34 -10
b 3.92  4.8 -5.1 4.7  45 -30 -22
b 4.02  5.7 -5.0 3.9  40 -30 -18
b 4.52  -0.6 0.2 -1.0  -3 1 3
b 4.84  0 0 0  0 0 0
g 0.80 17  2.0 -1.2
g 2.38 15  -1.6 1.0
g 4.03 0  0 0
h 0.00 grip grip
h 0.05 grip grip
h 0.24 look_open eye  52 -7 -18  .80 .42 .42  -.38 -.10 .92
h 0.46 look_loose eye  46 -14 -36  .60 .50 .62  -.10 -.50 .85
h 2.58 look_loose eye  47 -20 -33  .45 .54 .70  .10 -.62 .78
h 3.10 look_loose eye  53.0 -15.0 -11.5  .35 .62 .70  .20 -.72 .66
h 3.36 look_pinchopen part -1.72 13.29 -4.03  -0.77 0.38 0.51  0.36 0.93 -0.10
h 3.50 look_pinchglock part -2.43 13.19 1.78  -0.791 0.350 0.502  0.354 0.931 -0.092
h 3.94 look_pinchglock part -2.43 13.19 1.78  -0.791 0.350 0.502  0.354 0.931 -0.092
h 4.06 look_pinchopen gun -2.37 12.63 -3.49  -0.77 0.40 0.50  0.39 0.91 -0.12
h 4.23 look_pinchopen gun 3.67 8.46 -3.6  -0.40 0.80 0.45  0.70 0.22 0.55
h 4.48 grip grip
h 4.84 grip grip
p 3.50 0
p 3.76 1.8
p 3.94 2.0
p 3.97 0
s 0.04 Lift 0.9 0
s 0.74 Grip 0.9 0
s 1.66 Turn 0.9 0
s 2.32 Grip 0.9 0
s 3.44 Pat 0.7 0
s 3.52 Ease 0.8 1
s 3.91 Home 0.75 1
s 3.97 - 0 8
s 4.42 Rest 0.9 0

look BP_Glock rack
b 0.00  0 0 0  0 0 0
b 0.15  -0.6 -0.4 -1.3  -3 -3 5
b 0.68  1.0 -4.1 0.8  65 18 -44
b 1.12  0.9 -4.2 1.2  68 25 -57
b 1.40  1.0 -4.3 0.9  68 28 -61
b 1.62  0.8 -4.2 0.6  70 28 -62
b 2.24  4.8 -5.2 4.9  50 -34 -10
b 2.42  4.9 -5.1 4.7  48 -32 -14
b 2.58  4.1 -5.2 4.6  52 -33 -17
b 2.72  5.8 -5.0 4.2  43 -31 -14
b 3.02  4.6 -5.1 4.5  48 -40 2
b 3.38  3.3 -5.3 4.6  51 -57 26
b 3.82  3.5 -5.6 5.0  48 -61 39
b 4.38  -0.6 0.2 -1.0  -3 1 3
b 4.70  0 0 0  0 0 0
g 0.80 16  -1.8 1.0
g 3.24 15  1.6 -1.0
g 3.90 0  0 0
h 0.00 grip grip
h 0.05 grip grip
h 0.24 look_open eye  52 -7 -18  .80 .42 .42  -.38 -.10 .92
h 0.46 look_loose eye  46 -14 -36  .60 .50 .62  -.10 -.50 .85
h 1.50 look_loose eye  47 -20 -33  .45 .54 .70  .10 -.62 .78
h 1.98 look_loose eye  53.0 -15.0 -11.5  .35 .62 .70  .20 -.72 .66
h 2.23 look_pinchopen part -1.72 13.29 -4.03  -0.77 0.38 0.51  0.36 0.93 -0.10
h 2.38 look_pinchglock part -2.43 13.19 1.78  -0.791 0.350 0.502  0.354 0.931 -0.092
h 2.52 look_rackglock part -2.43 13.19 1.78  -0.791 0.350 0.502  0.354 0.931 -0.092
h 2.67 look_rackglock part -2.43 13.19 1.78  -0.791 0.350 0.502  0.354 0.931 -0.092
h 2.79 look_pinchopen gun -2.37 12.63 -3.49  -0.77 0.40 0.50  0.39 0.91 -0.12
h 2.98 look_loose eye  52 -14.5 -17.5  .55 .52 .64  -.10 -.55 .80
h 3.22 look_loose eye  47 -17 -35  .55 .50 .66  -.05 -.55 .82
h 3.84 look_rest eye  50 -19 -29  .74 .46 .48  -.42 -.02 .90
h 4.14 look_open eye  54 -8 -14.5  .84 .40 .36  -.36 -.12 .92
h 4.36 grip grip
h 4.70 grip grip
p 2.43 0
p 2.57 3.7
p 2.67 3.7
p 2.70 0
s 0.04 Lift 0.9 0
s 1.66 Turn 0.9 0
s 2.32 Pat 0.7 0
s 2.43 Pull 0.85 3
s 2.64 Home 0.9 1
s 2.70 - 0 10
s 3.18 Grip 0.9 0
s 3.80 Lift 0.5 0
s 4.30 Rest 0.9 0
)IM"
R"IM(

look BP_Pistol check
b 0.00  0 0 0  0 0 0
b 0.16  -0.8 0.4 -1.3  -4 2 -5
b 0.68  3.0 -5.2 2.9  60 -50 18
b 1.08  3.2 -5.9 2.6  57 -42 33
b 1.40  2.9 -6.3 3.5  57 -38 46
b 1.62  2.6 -6.5 3.0  55 -41 53
b 2.24  4.6 -5.6 4.3  50 -34 -10
b 2.78  4.6 -5.5 4.1  45 -30 -22
b 2.88  5.5 -5.4 3.3  41 -30 -18
b 3.52  2.7 -2.7 -0.4  67 20 -46
b 4.06  2.2 -3.0 0.0  70 28 -60
b 4.66  -0.6 0.2 -1.0  -3 1 3
b 4.98  0 0 0  0 0 0
g 0.80 17  2.0 -1.2
g 3.58 15  -1.6 1.0
g 4.20 0  0 0
h 0.00 grip grip
h 0.05 grip grip
h 0.24 look_open eye  52 -7 -18  .80 .42 .42  -.38 -.10 .92
h 0.46 look_loose eye  46 -14 -36  .60 .50 .62  -.10 -.50 .85
h 1.46 look_loose eye  47 -20 -33  .45 .54 .70  .10 -.62 .78
h 1.94 look_loose eye  53.5 -15.0 -11.5  .35 .62 .70  .20 -.72 .66
h 2.18 look_pinchopen part -1.57 13.43 -3.89  -0.74 0.42 0.52  0.44 0.89 -0.08
h 2.32 look_pinchpistol part -1.96 13.89 2.25  -0.747 0.406 0.526  0.437 0.897 -0.071
h 2.78 look_pinchpistol part -1.96 13.89 2.25  -0.747 0.406 0.526  0.437 0.897 -0.071
h 2.88 look_pinchopen gun -1.66 13.03 -2.88  -0.74 0.43 0.52  0.44 0.89 -0.10
h 3.16 look_loose eye  48 -16 -33  .40 .54 .74  .02 -.70 .70
h 4.08 look_rest eye  48 -16 -31  .72 .40 .55  -.40 -.05 .90
h 4.38 look_open eye  51.5 -5 -19  .84 .40 .36  -.36 -.12 .92
h 4.64 grip grip
h 4.98 grip grip
p 2.36 0
p 2.60 1.8
p 2.78 2.0
p 2.81 0
s 0.04 Lift 0.9 0
s 0.74 Grip 0.9 0
s 1.66 Turn 0.7 0
s 2.26 Pat 0.7 0
s 2.38 Ease 0.85 1
s 2.75 Home 0.75 1
s 2.81 - 0 8
s 2.98 Turn 0.8 0
s 3.52 Grip 0.9 0
s 4.58 Rest 0.9 0

look BP_Pistol rack
b 0.00  0 0 0  0 0 0
b 0.15  -0.8 0.4 -1.3  -4 2 -5
b 0.72  4.5 -5.5 4.3  50 -32 -7
b 0.92  4.7 -5.5 4.0  47 -31 -12
b 1.09  3.9 -5.6 4.0  51 -32 -15
b 1.23  5.7 -5.4 3.5  42 -30 -12
b 1.62  3.9 -5.3 3.4  54 -44 8
b 1.98  3.1 -5.4 2.9  59 -48 24
b 2.36  2.9 -6.1 3.4  57 -39 42
b 2.62  2.6 -6.4 3.0  55 -41 52
b 3.24  2.7 -2.7 -0.3  67 20 -46
b 3.74  2.2 -3.0 0.0  70 28 -60
b 4.34  -0.6 0.2 -1.0  -3 1 3
b 4.66  0 0 0  0 0 0
g 1.82 16  1.8 -1.1
g 3.30 15  -1.6 1.0
g 3.88 0  0 0
h 0.00 grip grip
h 0.05 grip grip
h 0.30 look_open gun 5.04 7.38 -4.86  -0.42 0.80 0.42  0.66 0.24 0.60
h 0.56 look_pinchopen part -1.39 13.32 -4.11  -0.74 0.42 0.52  0.44 0.89 -0.08
h 0.76 look_pinchpistol part -1.96 14.45 2.24  -0.747 0.406 0.526  0.437 0.897 -0.071
h 1.02 look_rackpistol part -1.96 14.45 2.24  -0.747 0.406 0.526  0.437 0.897 -0.071
h 1.18 look_rackpistol part -1.96 14.45 2.24  -0.747 0.406 0.526  0.437 0.897 -0.071
h 1.28 look_pinchopen gun -1.66 13.03 -2.88  -0.74 0.43 0.52  0.44 0.89 -0.10
h 1.46 look_loose eye  52 -14.5 -17.5  .55 .52 .64  -.10 -.55 .80
h 1.70 look_loose eye  47 -17 -35  .55 .50 .66  -.05 -.55 .82
h 3.76 look_rest eye  48 -16 -31  .72 .40 .55  -.40 -.05 .90
h 4.06 look_open eye  51.5 -5 -19  .84 .40 .36  -.36 -.12 .92
h 4.32 grip grip
h 4.66 grip grip
p 0.93 0
p 1.08 4.4
p 1.18 4.4
p 1.21 0
s 0.04 Lift 0.8 0
s 0.70 Pat 0.7 0
s 0.95 Pull 0.85 3
s 1.15 Home 0.9 1
s 1.21 - 0 10
s 1.76 Grip 0.9 0
s 2.72 Turn 0.9 0
s 3.24 Grip 0.9 0
s 4.26 Rest 0.9 0

look BP_SMG knob
b 0.00  0 0 0  0 0 0
b 0.16  -0.8 0.5 -1.4  -4 2 -6
b 0.66  2.6 -5.2 5.2  43 -61 5
b 1.04  3.1 -6.0 4.7  37 -52 18
b 1.40  3.2 -6.5 5.6  33 -56 33
b 1.72  2.8 -6.9 5.0  36 -62 41
b 2.36  3.8 -5.4 4.2  57 2 -40
b 2.80  3.6 -5.5 3.8  55 7 -49
b 2.98  3.6 -5.4 3.7  55 8 -51
b 3.08  4.5 -5.2 3.0  50 5 -47
b 3.62  3.6 -4.8 1.8  61 17 -58
b 4.12  3.3 -5.0 2.3  64 23 -68
b 4.72  -0.6 0.2 -1.0  -3 1 3
b 5.04  0 0 0  0 0 0
g 0.82 17  2.0 -1.2
g 3.68 15  -1.6 1.0
g 4.26 0  0 0
h 0.00 grip grip
h 0.05 grip grip
h 0.24 look_open eye  52 -8 -18  .80 .42 .42  -.38 -.10 .92
h 0.46 look_loose eye  46 -15 -36  .60 .50 .62  -.10 -.50 .85
h 1.62 look_loose eye  50 -21 -33  .52 .44 .72  -.20 -.40 .88
h 2.04 look_knobopen eye  61 -16 -11.5  .60 .50 .62  -.40 -.34 .84
h 2.31 look_knobopen part 7.77 8.74 10.42  -0.72 0.68 -0.14  -0.21 -0.02 0.98
h 2.44 look_knob part 6.22 8.12 9.16  -0.653 0.754 -0.066  -0.181 -0.035 0.983
h 2.96 look_knob part 6.22 8.12 9.16  -0.653 0.754 -0.066  -0.181 -0.035 0.983
h 3.08 look_knobopen gun 7.97 6.5 10.96  -0.69 0.72 -0.10  -0.20 -0.03 0.98
h 3.30 look_loose eye  50 -16.5 -20  .60 .50 .62  -.25 -.30 .90
h 3.52 look_loose eye  47 -18 -36  .55 .50 .66  -.05 -.55 .82
h 4.14 look_rest eye  48 -16 -31  .72 .40 .55  -.40 -.05 .90
h 4.44 look_open eye  51.5 -5 -19  .84 .40 .36  -.36 -.12 .92
h 4.70 grip grip
h 5.04 grip grip
p 2.48 0
p 2.76 1.4
p 2.96 1.5
p 2.99 0
s 0.04 Lift 0.9 0
s 0.76 Grip 0.9 0
s 1.76 Turn 0.9 0
s 2.38 Pat 0.7 0
s 2.48 Ease 0.9 2
s 2.93 Home 0.8 8
s 3.12 Turn 0.5 0
s 3.62 Grip 0.9 0
s 4.64 Rest 0.9 0

look BP_SMG cock
b 0.00  0 0 0  0 0 0
b 0.15  -0.8 0.4 -1.3  -4 2 -5
b 0.74  4.0 -5.5 4.2  58 2 -38
b 0.94  3.8 -5.5 3.9  56 5 -45
b 1.09  3.0 -5.6 4.0  60 3 -49
b 1.22  4.7 -5.3 3.1  50 4 -43
b 1.66  3.6 -4.8 1.9  61 17 -58
b 2.08  3.3 -5.0 2.3  64 23 -67
b 2.70  3.0 -5.9 4.8  39 -52 15
b 3.04  3.1 -6.4 5.3  34 -57 33
b 3.26  3.3 -6.3 3.8  30 -53 25
b 3.46  3.0 -6.7 6.5  38 -61 43
b 3.80  3.0 -6.6 5.0  35 -58 36
b 4.40  -0.6 0.2 -1.0  -3 1 3
b 4.72  0 0 0  0 0 0
g 1.80 15  -1.6 1.0
g 2.88 17  1.8 -1.1
g 3.92 0  0 0
h 0.00 grip grip
h 0.05 grip grip
h 0.22 look_open eye  52 -8 -18  .80 .42 .42  -.38 -.10 .92
h 0.42 look_open eye  54 -15.5 -14.5  .68 .46 .56  -.42 -.24 .87
h 0.60 look_knobopen part 8.55 6.74 10.84  -0.72 0.68 -0.14  -0.21 -0.02 0.98
h 0.76 look_knob part 6.22 8.12 9.16  -0.653 0.754 -0.066  -0.181 -0.035 0.983
h 1.16 look_knob part 6.22 8.12 9.16  -0.653 0.754 -0.066  -0.181 -0.035 0.983
h 1.27 look_knobopen gun 7.97 6.5 10.96  -0.69 0.72 -0.10  -0.20 -0.03 0.98
h 1.48 look_loose eye  50 -16.5 -20  .60 .50 .62  -.25 -.30 .90
h 1.70 look_loose eye  47 -18 -36  .55 .50 .66  -.05 -.55 .82
h 3.84 look_rest eye  50 -19 -29  .74 .46 .48  -.42 -.02 .90
h 4.14 look_open eye  54 -8 -14.5  .84 .40 .36  -.36 -.12 .92
h 4.38 grip grip
h 4.72 grip grip
p 0.96 0
p 1.07 1.6
p 1.15 1.6
p 1.18 0
s 0.04 Lift 0.9 0
s 0.70 Pat 0.7 0
s 0.965 Pull 0.9 3
s 1.12 Home 0.9 0
s 1.18 - 0 10
s 1.74 Grip 0.9 0
s 2.12 Turn 0.9 0
s 2.82 Grip 0.9 0
s 3.34 Turn 0.35 0
s 4.32 Rest 0.9 0

look BP_AK bolt 0.7
b 0.00  0 0 0  0 0 0
b 0.18  -0.9 0.7 -1.7  -4 3 -6
b 0.94  14.6 -9.4 7.0  15 -60 4
b 1.40  15.6 -10.2 6.1  18 -56 14
b 1.84  15.0 -10.7 6.8  13 -62 9
b 2.66  12.6 -8.6 1  52 -5 -23
b 3.08  12.8 -8.9 0.4  55 -2 -28
b 3.40  11.4 -8 0.9  50 -7 -19
b 3.52  11.3 -7.9 0.9  50 -7 -19
b 3.76  12.6 -8.5 0.5  52.5 -5 -23
b 4.10  13.1 -8.8 0.4  53 -3 -26
b 4.34  12.2 -8.4 0.7  51 -6 -22
b 4.44  12.1 -8.4 0.7  51 -6 -22
b 4.70  12.7 -8.6 0.6  52 -5 -24
b 5.20  12.6 -8.8 0.4  55 -2 -26
b 5.94  -0.7 0.2 -1.2  -3 1 3
b 6.30  0 0 0  0 0 0
r 2.42 grip grip
r 2.68 look_srout gun  -8.8 3.4 5.4  -0.02 0.93 0.36  0.20 -0.32 0.93
r 2.98 look_akrack part  -7.11 17.64 11.01  -0.072 0.897 0.435  0.617 0.200 0.761
r 3.45 look_akrack part  -7.11 17.64 11.01  -0.072 0.897 0.435  0.617 0.200 0.761
r 3.452 look_akrack gun  -7.11 12.51 11.01  -0.072 0.897 0.435  0.617 0.200 0.761
r 3.56 look_akfree gun  -9.8 11.7 11.4  -0.072 0.897 0.435  0.617 0.200 0.761
r 3.76 look_akfree gun  -10.3 12.7 11.3  -0.072 0.897 0.435  0.617 0.200 0.761
r 3.95 look_akfree gun  -9.4 17.0 11.4  -0.072 0.897 0.435  0.617 0.200 0.761
r 4.10 look_akrack part  -7.11 17.64 11.01  -0.072 0.897 0.435  0.617 0.200 0.761
r 4.38 look_akrack part  -7.11 17.64 11.01  -0.072 0.897 0.435  0.617 0.200 0.761
r 4.382 look_akrack gun  -7.11 15.075 11.01  -0.072 0.897 0.435  0.617 0.200 0.761
r 4.49 look_akfree gun  -9.8 14.2 11.4  -0.072 0.897 0.435  0.617 0.200 0.761
r 4.68 look_akfree gun  -10.2 12.4 10.4  -0.072 0.897 0.435  0.617 0.200 0.761
r 4.98 look_srout gun  -8.8 3.4 5.4  -0.02 0.93 0.36  0.20 -0.32 0.93
r 5.26 grip grip
g 0.98 15  1.6 -1.0
g 2.10 0  0 0
l 1.30 16
l 5.14 13
p 3.08 0
p 3.40 6
p 3.50 6
p 3.545 4
p 3.585 0
p 4.12 0
p 4.34 3
p 4.42 3
p 4.455 2
p 4.485 0
s 0.04 Lift 0.9 0
s 0.92 Grip 0.9 0
s 1.24 Grip 0.7 0
s 1.94 Turn 0.9 0
s 2.92 Pat 0.7 0
s 3.24 SW_AK_Bolt 0.8 5 0 .21
s 3.562 SW_AK_Bolt 0.85 4 .23 .28
s 4.04 Pat 0.4 0
s 4.21 SW_AK_Bolt 0.4 1.5 0 .12
s 4.453 SW_AK_Bolt 0.65 2.5 .23 .28
s 5.20 Pat 0.9 2
s 5.86 Rest 0.95 0

look BP_AK turn 0.7
b 0.00  0 0 0  0 0 0
b 0.17  -0.8 0.5 -1.6  -4 3 -5
b 0.94  13.3 -9.8 0.0  52 22 -44
b 1.44  13.0 -10.3 0.4  49 29 -55
b 1.92  13.3 -9.7 -0.3  53 34 -61
b 2.70  14.8 -9.6 6.9  15 -60 5
b 3.12  15.4 -10.2 6.0  18 -55 13
b 3.32  15.1 -10.3 4.3  12 -58 8
b 3.52  15.3 -10.4 7.7  21 -63 16
b 3.90  15.2 -10.5 6.3  15 -60 10
b 4.66  -0.7 0.2 -1.2  -3 1 3
b 5.02  0 0 0  0 0 0
g 1.06 15  -1.5 1.0
g 2.94 14  1.6 -1.0
g 4.10 0  0 0
l 1.42 17
l 3.26 12
s 0.04 Lift 0.9 0
s 1.00 Grip 0.9 0
s 1.36 Grip 0.7 0
s 1.98 Turn 0.95 0
s 2.88 Grip 0.9 0
s 3.36 Shake 0.75 2
s 4.58 Rest 0.95 0
)IM"
R"IM(

look BP_AssualtRifle check 0.8
b 0.00  0 0 0  0 0 0
b 0.18  -0.9 0.6 -1.7  -4 2 -5
b 0.92  13.8 -9.0 5.8  30 28 -33
b 1.24  14.4 -9.3 5.2  33 32 -38
b 1.62  13.6 -9.6 6.0  29 29 -31
b 2.06  14.2 -9.2 6.6  27 33 -39
b 2.26  14.4 -9.4 6.1  30 31 -36
b 2.42  13.2 -9.0 6.6  26 28 -32
b 3.16  14.6 -9.6 6.9  15 -60 5
b 3.62  15.4 -10.3 6.0  19 -56 14
b 4.02  15.0 -10.6 6.5  14 -61 9
b 4.76  -0.7 0.2 -1.2  -3 1 3
b 5.12  0 0 0  0 0 0
g 1.30 12  -1.2 1.0
g 3.34 14  1.5 -1.0
g 4.20 0  0 0
l 3.52 16
h 0.00 grip grip
h 0.40 grip grip
h 0.66 look_open gun  10.0 23.0 -1.0  -0.55 0.62 0.55  0.65 -0.05 0.72
h 0.84 look_arnear gun  9.6 7.0 15.4  -0.93 0.30 0.20  -0.10 -0.75 0.65
h 1.02 look_arnear part  7.2 1.7 15.3  -0.959 0.267 0.093  -0.206 -0.966 0.157
h 1.14 look_archarge part  5.88 1.63 14.79  -0.959 0.267 0.093  -0.206 -0.966 0.157
h 2.28 look_archarge part  5.88 1.63 14.79  -0.959 0.267 0.093  -0.206 -0.966 0.157
h 2.31 look_archarge gun  5.88 -1.11 14.79  -0.959 0.267 0.093  -0.206 -0.966 0.157
h 2.46 look_arnear gun  8.4 0.4 15.6  -0.95 0.28 0.12  -0.20 -0.92 0.33
h 2.70 look_open gun  10.0 23.0 -1.0  -0.55 0.62 0.55  0.65 -0.05 0.72
h 2.96 grip grip
h 5.12 grip grip
m 0.74 2.56
p 1.24 0
p 1.62 3.2
p 1.80 2.8
p 2.10 3.3
p 2.28 3.2
p 2.35 0
s 0.04 Lift 0.9 0
s 0.40 Grip 0.7 0
s 1.08 Pat 0.7 0
s 1.24 Pull 0.75 1
s 1.76 Grip 0.8 0
s 2.24 Home 0.9 2
s 2.35 - 0 9
s 2.48 Turn 0.8 0
s 2.90 Pat 0.9 2
s 3.46 Grip 0.8 0
s 4.68 Rest 0.95 0

look BP_AssualtRifle slap 0.8
b 0.00  0 0 0  0 0 0
b 0.17  -0.8 0.5 -1.6  -4 3 -5
b 0.92  14.6 -9.4 7.0  15 -60 5
b 1.36  15.2 -10.0 6.3  18 -56 12
b 1.60  15.0 -9.7 6.6  16 -58 8
b 1.90  15.3 -10.4 6.0  18 -56 13
b 2.10  15.0 -10.4 6.8  14 -61 8
b 2.92  13.2 -9.4 1.6  45 27 -44
b 3.30  12.9 -9.9 1.2  42 32 -52
b 3.66  13.2 -9.5 1.8  46 29 -46
b 4.42  -0.7 0.2 -1.2  -3 1 3
b 4.78  0 0 0  0 0 0
g 1.10 14  1.5 -1.0
g 3.02 14  -1.4 1.0
g 3.80 0  0 0
l 3.20 15
h 0.00 grip grip
h 1.02 grip grip
h 1.24 look_open gun  9.5 23.0 0.0  -0.45 0.50 0.74  0.40 -0.65 0.64
h 1.44 look_pat gun  6.6 13.0 5.0  -0.10 -0.30 0.95  -0.05 -0.95 -0.30
h 1.56 look_pat gun  3.8 13.6 6.2  -0.04 -0.34 0.94  -0.02 -0.94 -0.34
h 1.72 look_pat gun  3.6 13.8 6.3  -0.04 -0.30 0.95  -0.02 -0.95 -0.30
h 1.84 look_pat gun  6.8 15.2 5.4  -0.12 -0.16 0.98  0.02 -0.98 -0.18
h 2.02 look_open gun  9.6 22.6 0.4  -0.45 0.50 0.74  0.40 -0.65 0.64
h 2.24 grip grip
h 4.78 grip grip
s 0.04 Lift 0.9 0
s 1.00 Grip 0.8 0
s 1.50 Slap 0.9 7
s 2.18 Pat 0.8 1
s 2.28 Turn 0.9 0
s 3.14 Grip 0.8 0
s 4.34 Rest 0.95 0

look BP_shotgun check 0.7
b 0.00  0 0 0  0 0 0
b 0.20  -1.0 0.7 -1.8  -4 3 -5
b 1.08  12.4 -8 -2.4  43 -9 -23
b 1.58  12.8 -8.3 -3.2  46 -7 -29
b 1.90  11.4 -7.4 -2.7  41 -12 -20
b 2.02  11.3 -7.4 -2.7  41 -12 -20
b 2.26  12.6 -7.9 -3.1  43.5 -9.5 -24.5
b 2.60  13.1 -8.2 -3.2  44 -8 -27
b 2.84  12.2 -7.8 -2.9  42 -11 -23
b 2.94  12.1 -7.8 -2.9  42 -11 -23
b 3.20  12.7 -8 -2.9  43 -10 -24.5
b 3.58  12.6 -8 -3.2  41 -13 -21
b 4.38  15.4 -8.6 5.6  14 -58 4
b 4.88  16.2 -9.3 4.8  17 -54 12
b 5.78  -0.8 0.2 -1.3  -3 1 3
b 6.16  0 0 0  0 0 0
r 0.92 grip grip
r 1.18 look_srout gun  -8.6 2.8 4.4  -0.02 0.93 0.36  0.20 -0.32 0.93
r 1.48 look_sgrack part  -6.16 16.35 10.65  0.113 0.810 0.576  0.924 -0.238 0.298
r 1.95 look_sgrack part  -6.16 16.35 10.65  0.113 0.810 0.576  0.924 -0.238 0.298
r 1.952 look_sgrack gun  -6.16 10.65 10.65  0.113 0.810 0.576  0.924 -0.238 0.298
r 2.06 look_sgfree gun  -8.9 9.8 11.1  0.113 0.810 0.576  0.924 -0.238 0.298
r 2.26 look_sgfree gun  -9.5 11.0 10.9  0.113 0.810 0.576  0.924 -0.238 0.298
r 2.45 look_sgfree gun  -8.6 15.7 11.0  0.113 0.810 0.576  0.924 -0.238 0.298
r 2.60 look_sgrack part  -6.16 16.35 10.65  0.113 0.810 0.576  0.924 -0.238 0.298
r 2.88 look_sgrack part  -6.16 16.35 10.65  0.113 0.810 0.576  0.924 -0.238 0.298
r 2.882 look_sgrack gun  -6.16 13.5 10.65  0.113 0.810 0.576  0.924 -0.238 0.298
r 2.99 look_sgfree gun  -8.9 12.6 11.1  0.113 0.810 0.576  0.924 -0.238 0.298
r 3.18 look_sgfree gun  -9.4 10.8 10.0  0.113 0.810 0.576  0.924 -0.238 0.298
r 3.48 look_srout gun  -8.6 2.8 4.4  -0.02 0.93 0.36  0.20 -0.32 0.93
r 3.76 grip grip
l 3.80 14
g 4.46 14  1.4 -1.0
g 5.06 0  0 0
p 1.58 0
p 1.90 6
p 2.00 6
p 2.045 4
p 2.085 0
p 2.62 0
p 2.84 3
p 2.92 3
p 2.955 2
p 2.985 0
s 0.04 Lift 0.9 0
s 0.86 Grip 0.7 0
s 1.42 Pat 0.7 0
s 1.58 Pull 0.85 5
s 2.02 Home 0.8 4
s 2.54 Pat 0.4 0
s 2.62 Nudge 0.8 1.5
s 2.925 Home 0.55 2.5
s 3.62 Turn 0.85 0
s 3.70 Pat 0.7 0
s 4.40 Grip 0.9 0
s 5.70 Rest 0.95 0

look BP_shotgun heft 0.7
b 0.00  0 0 0  0 0 0
b 0.18  -1.0 0.6 -1.7  -4 3 -5
b 1.00  15.4 -8.6 5.8  14 -58 3
b 1.40  16.1 -9.2 5.0  17 -54 11
b 1.60  15.7 -9.3 3.4  11 -56 7
b 1.80  15.9 -9.4 7.2  20 -61 14
b 2.14  15.8 -9.5 5.2  14 -57 8
b 2.94  12.6 -10.7 -2.8  46 28 -52
b 3.36  12.2 -11.2 -3.2  44 33 -59
b 3.74  12.6 -10.7 -2.5  47 29 -53
b 4.52  -0.8 0.2 -1.3  -3 1 3
b 4.90  0 0 0  0 0 0
g 1.18 14  1.5 -1.0
g 3.06 14  -1.4 1.0
g 3.90 0  0 0
l 1.16 15
l 1.94 13
l 3.22 14
s 0.04 Lift 0.9 0
s 1.10 Grip 0.9 0
s 1.54 Shells 0.9 2
s 1.76 Shells 1 3
s 2.26 Turn 0.9 0
s 3.00 Grip 0.9 0
s 4.44 Rest 0.95 0

look BP_SniperRifle bolt 0.6
b 0.00  0 0 0  0 0 0
b 0.18  -1.0 0.6 -1.7  -4 3 -5
b 0.98  18.6 -8.2 3.6  27 -13 -36
b 1.44  19.2 -8.0 3.0  28 -12 -39
b 1.70  18.8 -7.8 3.4  27 -13 -34
b 2.18  19.4 -8.2 3.4  35 -7 -40
b 2.72  19.8 -8.4 2.8  37 -5 -43
b 3.02  19.0 -7.9 3.6  31 -10 -36
b 3.26  18.8 -7.7 2.8  27 -13 -38
b 4.12  14.6 -10.0 6.2  16 -60 1
b 4.64  15.0 -10.3 5.4  19 -56 7
b 5.52  -0.6 0.2 -1.2  -3 1 3
b 5.90  0 0 0  0 0 0
r 0.84 grip grip
r 1.10 look_srout gun  -8.2 0.4 2.8  0.04 0.95 0.30  0.02 -0.30 0.95
r 1.26 look_srnear gun  -10.2 2.8 5.6  -0.02 0.86 0.50  0.06 -0.52 0.85
r 1.44 look_srbolt part  -8.17 4.27 6.71  -0.059 0.832 0.552  0.085 -0.603 0.793
r 2.44 look_srbolt part  -8.17 4.27 6.71  -0.059 0.832 0.552  0.085 -0.603 0.793
r 2.57 look_srnear part  -9.6 3.6 8.0  -0.27 0.83 0.49  0.05 -0.52 0.85
r 2.76 look_srpalm part  -5.72 5.10 10.09  -0.466 0.793 0.393  0.024 -0.415 0.909
r 3.02 look_srpalm part  -5.72 5.10 10.09  -0.466 0.793 0.393  0.024 -0.415 0.909
r 3.14 look_srpalm part  -6.50 5.00 9.70  -0.466 0.793 0.393  0.024 -0.415 0.909
r 3.32 look_srnear gun  -10.2 2.8 5.6  -0.02 0.86 0.50  0.06 -0.52 0.85
r 3.48 look_srout gun  -8.2 0.4 2.8  0.04 0.95 0.30  0.02 -0.30 0.95
r 3.74 grip grip
p 1.50 0 0
p 1.62 0 58
p 1.66 0 58
p 1.85 6.7 58
p 2.80 7.0 58
p 2.98 0 58
p 3.02 0 58
p 3.12 0 0
s 0.04 Lift 0.9 0
s 1.38 Pat 0.6 0
s 1.51 SW_Sniper_Bolt 0.8 3 0 .38
s 1.83 - 0 4
s 2.70 Grip 0.7 0
s 2.92 SW_Sniper_Bolt 0.9 0 .42 .24
s 2.98 - 0 7
s 3.36 Turn 0.9 0
s 3.68 Pat 0.6 0
s 5.44 Rest 0.95 0

look BP_SniperRifle turn 0.6
b 0.00  0 0 0  0 0 0
b 0.18  -1.0 0.6 -1.7  -4 3 -5
b 1.06  14.8 -11.0 2.6  45 -42 9
b 1.50  15.4 -11.3 1.8  41 -46 13
b 2.10  15.6 -10.2 5.8  17 -57 15
b 2.52  16.1 -10.4 4.7  14 -60 6
b 2.80  15.7 -10.2 5.6  19 -55 10
b 3.56  14.4 -10.2 -0.4  48 24 -49
b 3.98  14.9 -10.6 -1.3  45 30 -57
b 4.32  14.6 -10.2 -0.6  48 25 -51
b 5.14  -0.8 0.2 -1.3  -3 1 3
b 5.54  0 0 0  0 0 0
g 1.24 13  1.4 -1.0
g 3.60 13  -1.3 1.0
g 4.44 0  0 0
l 1.34 14
l 2.42 12
l 3.80 14
s 0.04 Lift 0.9 0
s 1.18 Grip 0.9 0
s 1.60 Turn 0.8 0
s 2.36 Grip 0.8 0
s 2.90 Turn 0.9 0
s 3.54 Grip 0.8 0
s 5.06 Rest 0.95 0

# rack <gun>: the trigger hand at the handle in a reload that has keys of its own, in seconds of the reload; the gun's clip moves the handle, p says how
rack BP_LMG
p 4.224 0
p 4.392 7
r 3.93 grip grip
r 4.05 look_srout gun  -9.4 5.6 7.0  -0.02 0.94 0.30  0.45 -0.28 0.85
r 4.20 look_lmrack part  -8.00 13.71 11.83  0.189 0.865 0.464  0.989 -0.128 0.068
r 4.425 look_lmrack part  -8.00 13.71 11.83  0.189 0.865 0.464  0.989 -0.128 0.068
r 4.427 look_lmrack gun  -8.00 7.41 11.83  0.189 0.865 0.464  0.989 -0.128 0.068
r 4.51 look_akfree gun  -10.58 6.76 12.10  0.189 0.865 0.464  0.989 -0.128 0.068
r 4.62 look_srout gun  -9.2 4.4 6.4  -0.04 0.94 0.33  0.40 -0.30 0.87
r 4.775 grip grip

look BP_LMG charge 0.6
b 0.00  0 0 0  0 0 0
b 0.20  -1.0 0.6 -2.0  -5 3 -4
b 1.08  13.0 -8.4 4.4  32 -7 -36
b 1.52  13.8 -8.8 3.4  34 -5 -41
b 1.96  12.0 -7.9 3.7  30 -9 -33
b 2.19  15.0 -8.8 2.9  33 -6 -38
b 2.50  13.8 -8.6 4.2  32 -7 -36
b 2.84  13.6 -8.4 3.2  30 -10 -34
b 3.62  13.8 -9.8 6.4  15 -57 2
b 4.14  14.4 -10.2 5.0  19 -52 9
b 5.06  -0.8 0.3 -1.6  -3 1 3
b 5.50  0 0 0  0 0 0
r 0.92 grip grip
r 1.16 look_srout gun  -8.8 2.8 3.6  -0.06 0.93 0.35  0.12 -0.34 0.93
r 1.48 look_lmrack part  -8.00 13.71 11.83  0.189 0.865 0.464  0.989 -0.128 0.068
r 2.05 look_lmrack part  -8.00 13.71 11.83  0.189 0.865 0.464  0.989 -0.128 0.068
r 2.052 look_lmrack gun  -8.00 5.97 11.83  0.189 0.865 0.464  0.989 -0.128 0.068
r 2.16 look_akfree gun  -10.68 5.46 12.20  0.189 0.865 0.464  0.989 -0.128 0.068
r 2.36 look_akfree gun  -11.38 5.46 11.50  0.189 0.865 0.464  0.989 -0.128 0.068
r 2.68 look_srout gun  -8.8 2.8 3.6  -0.06 0.93 0.35  0.12 -0.34 0.93
r 2.96 grip grip
p 1.62 0
p 1.95 8.6
p 2.08 8.6
p 2.125 5.6
p 2.165 0
l 3.02 14
g 3.70 -3  1.3 -1.0
g 4.30 0  0 0
s 0.04 Lift 0.9 0
s 0.86 Grip 0.8 0
s 1.42 Pat 0.7 0
s 1.60 SW_LMG_Charge 0.9 6 0 .25
s 2.125 SW_LMG_Charge 0.9 9 .265 .33
s 2.90 Pat 0.8 0
s 3.02 Turn 0.9 0
s 3.14 Belt 0.8 0
s 3.64 Grip 0.8 0
s 4.98 Rest 0.95 0

look BP_LMG box 0.6
b 0.00  0 0 0  0 0 0
b 0.20  -1.0 0.6 -2.0  -5 3 -4
b 1.04  13.8 -10.8 5.4  20 -46 12
b 1.46  14.3 -11.2 4.4  24 -42 16
b 1.70  14.0 -10.2 5.0  20 -45 10
b 2.06  14.4 -10.8 5.5  22 -43 14
b 2.52  14.2 -10.4 4.6  17 -50 7
b 3.36  13.8 -9.8 0.4  46 24 -48
b 3.78  14.4 -10.2 -0.6  43 30 -56
b 4.12  14.0 -9.8 0.2  46 25 -50
b 4.96  -0.8 0.3 -1.6  -3 1 3
b 5.40  0 0 0  0 0 0
h 1.02 grip grip
h 1.25 look_open gun  11.0 22.6 -2.6  -0.55 0.62 0.55  0.65 -0.05 0.72
h 1.46 look_pat gun  12.4 13.4 -0.8  -0.05 0.44 0.90  0.10 -0.89 0.44
h 1.58 look_pat gun  8.30 12.6 1.6  -0.06 0.46 0.88  0.08 -0.88 0.46
h 1.66 look_pat gun  8.40 12.6 1.6  -0.06 0.46 0.88  0.08 -0.88 0.46
h 1.81 look_pat gun  13.2 14.8 -1.0  -0.20 0.48 0.85  0.26 -0.80 0.54
h 2.00 look_open gun  12.0 23.6 -2.2  -0.62 0.66 0.42  0.62 0.30 0.72
h 2.24 grip grip
g 2.62 -3  1.3 -1.0
g 4.20 0  0 0
l 3.50 14
s 0.04 Lift 0.9 0
s 1.52 Slap 0.9 8
s 2.18 Pat 0.7 0
s 2.62 Turn 0.9 0
s 2.74 Belt 0.8 0
s 3.44 Grip 0.8 0
s 4.88 Rest 0.95 0
)IM"
R"IM(

look BP_GranadeLuncher spin 0.7
b 0.00  0 0 0  0 0 0
b 0.18  -1.0 0.6 -1.9  -4 3 -5
b 0.98  13.4 -9.8 6.4  15 -55 7
b 1.42  13.9 -10.2 5.6  18 -51 12
b 1.66  14.0 -9.8 4.6  14 -55 5
b 1.96  13.6 -10.1 5.9  18 -52 11
b 2.50  14.0 -10.3 5.2  16 -55 7
b 3.34  12.2 -9.9 -1.8  45 25 -48
b 3.78  12.8 -10.3 -2.7  42 31 -56
b 4.12  12.4 -9.9 -1.9  46 26 -50
b 4.92  -0.8 0.2 -1.4  -3 1 3
b 5.32  0 0 0  0 0 0
h 0.92 grip grip
h 1.15 look_rest gun  10.4 25.0 -6.4  -0.62 0.74 0.10  0.40 -0.12 0.90
h 1.38 look_glbrush gun  10.4 15.0 1.2  -0.20 0.14 0.97  -0.24 -0.96 0.09
h 1.52 look_glbrush gun  8.70 14.4 -1.7  -0.240 0.169 0.956  -0.266 -0.954 0.137
h 1.59 look_glbrush gun  9.00 14.4 -4.6  -0.240 0.169 0.956  -0.266 -0.954 0.137
h 1.67 look_glbrush gun  9.10 14.6 -8.2  -0.26 0.18 0.95  -0.24 -0.96 0.12
h 1.82 look_rest gun  11.6 20.0 -9.0  -0.46 0.50 0.72  0.25 -0.60 0.72
h 2.00 look_rest gun  10.4 25.0 -6.4  -0.62 0.74 0.10  0.40 -0.12 0.90
h 2.23 grip grip
p 1.51 0 0
p 1.55 0 12
p 1.64 0 72
p 1.72 0 132
p 1.83 0 192
p 2.00 0 234
p 2.10 0 240
g 2.60 14  1.4 -1.0
g 4.22 0  0 0
l 3.50 14
s 0.04 Lift 0.9 0
s 1.46 Pat 0.8 0
s 1.51 Drum 1 3
s 2.18 Pat 0.7 0
s 2.62 Turn 0.9 0
s 3.44 Grip 0.9 0
s 4.84 Rest 0.95 0

look BP_GranadeLuncher turn 0.7
b 0.00  0 0 0  0 0 0
b 0.18  -1.0 0.8 -2.0  -4 -3 5
b 1.02  12.2 -9.8 -1.7  44 25 -47
b 1.52  12.9 -10.4 -2.6  40 31 -54
b 1.92  12.3 -9.7 -1.6  46 25 -47
b 2.72  14.6 -10.6 3.4  44 -43 9
b 3.24  14.1 -10.2 4.6  34 -50 3
b 3.70  13.8 -10.0 6.0  17 -57 10
b 4.12  14.2 -10.4 5.2  20 -53 5
b 4.90  -0.8 0.2 -1.5  -3 1 -3
b 5.30  0 0 0  0 0 0
l 1.20 14
g 2.90 14  -1.4 1.0
g 4.30 0  0 0
s 0.04 Lift 0.9 0
s 1.14 Grip 0.9 0
s 2.02 Turn 0.95 0
s 2.84 Grip 0.9 0
s 3.40 Turn 0.6 0
s 4.82 Rest 0.95 0

look BP_RocketLuncher knock 0.6
b 0.00  0 0 0  0 0 0
b 0.22  -1.2 0.8 -2.4  -4 3 -4
b 1.12  15.4 -11.2 4.8  13 -46 7
b 1.60  16.2 -12.0 3.7  17 -50 10
b 2.06  16.0 -11.7 4.2  15 -48 8
b 2.60  15.6 -11.4 4.7  13 -46 6
b 3.56  15.8 -10.0 2.4  27 17 -33
b 4.02  16.4 -10.5 1.7  23 21 -38
b 4.42  15.9 -10.1 2.4  27 18 -34
b 5.34  -0.9 0.3 -1.8  -3 1 3
b 5.80  0 0 0  0 0 0
h 1.06 grip grip
h 1.30 look_rest gun  6.0 25.0 -2.6  -0.78 0.40 0.48  0.42 0.10 0.90
h 1.54 look_knock gun  11.6 10.4 12.0  -0.86 0.10 0.50  0.20 -0.45 0.87
h 1.72 look_knock gun  7.81 11.00 13.53  -0.88 0.05 0.47  0.20 -0.50 0.80
h 1.78 look_knock gun  10.0 10.9 12.9  -0.87 0.08 0.48  0.20 -0.48 0.83
h 1.84 look_knock gun  7.81 11.00 13.53  -0.88 0.05 0.47  0.20 -0.50 0.80
h 2.00 look_rest gun  12.4 14.0 9.0  -0.82 0.22 0.53  0.30 -0.20 0.93
h 2.20 look_rest gun  6.0 25.0 -2.6  -0.78 0.40 0.48  0.42 0.10 0.90
h 2.44 grip grip
g 2.80 14  1.2 -1.0
g 4.60 0  0 0
l 3.70 14
s 0.04 Lift 0.9 0
s 1.66 Knock 1 4
s 1.78 Knock 0.7 5
s 2.38 Pat 0.8 0
s 2.70 Turn 0.95 0
s 3.64 Grip 0.9 0
s 5.26 Rest 0.95 0

look BP_RocketLuncher heave 0.6
b 0.00  0 0 0  0 0 0
b 0.22  -1.2 0.9 -2.6  -5 -3 4
b 1.14  15.7 -10.1 2.4  26 17 -32
b 1.66  16.4 -10.6 1.7  22 21 -38
b 2.08  15.9 -10.1 2.5  27 17 -33
b 2.96  15.2 -9.4 0.8  41 -22 3
b 3.36  15.5 -10.3 1.9  33 -37 10
b 3.80  16.4 -12.0 3.2  13 -51 7
b 4.02  16.2 -11.8 4.6  17 -48 9
b 4.46  16.0 -11.6 4.1  15 -46 5
b 5.40  -0.9 0.4 -1.9  -3 1 -3
b 5.86  0 0 0  0 0 0
l 1.34 14
g 3.02 14  -1.3 1.0
g 4.62 0  0 0
s 0.04 Lift 0.9 0
s 1.28 Grip 0.9 0
s 2.22 Turn 0.95 0
s 2.96 Grip 0.9 0
s 3.72 Pat 1 4
s 4.02 Grip 0.7 0
s 5.32 Rest 0.95 0
)IM"
R"IM(
# ---- the two of 0.24
trigger BP_DesertEagle 0.08 0.98 0.16  0.10 0.98 0.18  0.10 0.98 0.18
trigger BP_Dragunov 0.04 0.97 0.23  0.06 0.97 0.25  0.06 0.96 0.26

# its whole slide pulled back from behind, held open, and let go
look BP_DesertEagle rack 0.8
b 0.00  0 0 0  0 0 0
b 0.17  -1.0 0.5 -1.6  -5 2 -5
b 0.76  4.0 -5.2 3.2  58 -48 16
b 1.20  4.3 -6.0 2.7  55 -40 31
b 1.56  4.0 -6.3 3.4  55 -37 42
b 2.16  6.4 -5.0 5.0  24 -30 -16
b 2.46  6.6 -4.9 4.8  22 -28 -20
b 2.74  5.6 -5.1 5.2  26 -29 -22
b 3.30  5.8 -5.2 5.0  25 -28 -25
b 3.44  8.4 -4.8 3.6  13 -25 -17
b 4.16  3.6 -2.7 -0.2  66 20 -46
b 4.74  3.0 -3.0 0.3  69 28 -60
b 5.36  -0.7 0.2 -1.2  -4 1 3
b 5.74  0 0 0  0 0 0
g 0.90 17  2.0 -1.2
g 4.24 15  -1.6 1.0
g 4.88 0  0 0
h 0.00 grip grip
h 0.05 grip grip
h 0.26 look_open eye  52 -7 -18  .80 .42 .42  -.38 -.10 .92
h 0.50 look_loose eye  46 -14 -36  .60 .50 .62  -.10 -.50 .85
h 1.60 look_loose eye  48 -20 -33  .45 .54 .70  .10 -.62 .78
h 1.98 glover gun  8.6 1.6 10.4  -.821 .097 .563  .135 -.925 .356
h 2.18 glover gun  2.4 2.8 12.4  -.844 -.040 .534  .156 -.973 .173
h 2.38 glslide part  0.76 2.8 9.12  -.851 -.084 .519  .164 -.980 .111
h 3.32 glslide part  0.76 2.8 9.12  -.851 -.084 .519  .164 -.980 .111
h 3.40 glover gun  0.8 -5.0 11.4  -.833 -.016 .553  .143 -.972 .187
h 3.62 glover gun  6.0 -4.6 11.0  -.742 .248 .623  .091 -.883 .460
h 3.92 look_loose eye  48 -17 -34  .40 .54 .74  .02 -.70 .70
h 4.78 look_rest eye  48 -16 -31  .72 .40 .55  -.40 -.05 .90
h 5.08 look_open eye  51.5 -5 -19  .84 .40 .36  -.36 -.12 .92
h 5.34 grip grip
h 5.74 grip grip
p 2.48 0
p 2.78 7.0
p 3.32 7.2
p 3.36 0
s 0.04 Lift 0.9 0
s 0.84 Grip 0.9 0
s 1.74 Turn 0.8 0
s 2.32 Pat 0.8 0
s 2.48 Pull 0.95 3
s 3.30 Home 1 1
s 3.36 - 0 14
s 3.70 Turn 0.8 0
s 4.18 Grip 0.9 0
s 5.28 Rest 0.95 0

# how much it weighs: both sides, the magazine knocked home
look BP_DesertEagle heft 0.8
b 0.00  0 0 0  0 0 0
b 0.17  -1.0 0.5 -1.6  -5 2 -5
b 0.84  3.4 -2.7 -0.1  66 20 -46
b 1.34  3.0 -3.0 0.4  69 28 -60
b 1.76  3.4 -2.8 -0.2  66 22 -52
b 2.44  4.8 -5.4 5.2  46 -40 14
b 2.76  4.9 -5.5 5.0  45 -39 16
b 2.90  5.2 -5.3 7.4  52 -40 12
b 3.16  4.8 -5.5 5.0  45 -39 17
b 3.66  4.2 -6.1 3.4  55 -38 40
b 4.12  3.9 -6.3 3.0  53 -41 49
b 4.86  -0.7 0.2 -1.2  -4 1 3
b 5.24  0 0 0  0 0 0
g 0.94 15  -1.6 1.0
g 3.60 16  1.8 -1.1
g 4.34 0  0 0
h 0.00 grip grip
h 0.05 grip grip
h 0.28 look_open eye  52 -7 -18  .80 .42 .42  -.38 -.10 .92
h 0.54 look_loose eye  46 -14 -36  .60 .50 .62  -.10 -.50 .85
h 2.16 look_loose eye  47 -17 -35  .55 .50 .66  -.05 -.55 .82
h 2.56 look_pat gun  1.6 -0.6 -12.0  -.55 .82 -.10  .80 .58 .10
h 2.76 look_pat gun  1.4 -0.6 -11.0  -.55 .82 -.10  .80 .58 .10
h 2.86 look_pat gun  0.7 -0.3 -6.5  -.55 .82 -.10  .80 .58 .10
h 2.98 look_pat gun  0.7 -0.3 -6.5  -.55 .82 -.10  .80 .58 .10
h 3.24 look_loose gun  3.0 -1.6 -14.0  -.55 .82 -.10  .80 .58 .10
h 3.56 look_loose eye  47 -18 -35  .55 .50 .66  -.05 -.55 .82
h 4.28 look_rest eye  48 -16 -31  .72 .40 .55  -.40 -.05 .90
h 4.58 look_open eye  51.5 -5 -19  .84 .40 .36  -.36 -.12 .92
h 4.84 grip grip
h 5.24 grip grip
s 0.04 Lift 0.9 0
s 0.90 Grip 0.9 0
s 1.50 Turn 0.8 0
s 2.26 Turn 0.9 0
s 2.80 Home 0.9 0
s 2.86 - 0 -9
s 3.62 Grip 0.9 0
s 4.78 Rest 0.95 0

look BP_Dragunov bolt 0.6
b 0.00  0 0 0  0 0 0
b 0.18  -1.0 0.6 -1.7  -4 3 -5
b 1.00  19.0 -10.4 5.0  16 -58 6
b 1.50  20.0 -11.0 4.2  19 -54 14
b 1.96  19.4 -11.2 5.0  15 -60 9
b 2.80  17.0 -9.0 0.4  46 -5 -36
b 3.20  17.4 -9.3 -0.2  49 -3 -42
b 3.58  16.0 -8.4 0.4  44 -7 -34
b 4.06  16.2 -8.5 0.2  45 -6 -36
b 4.20  17.8 -9.4 -0.8  50 -3 -43
b 4.60  17.2 -9.1 -0.2  48 -4 -40
b 5.40  -0.7 0.2 -1.3  -3 1 3
b 5.80  0 0 0  0 0 0
r 2.46 grip grip
r 2.74 look_srout gun  -8.8 5.4 5.6  -0.02 0.93 0.36  0.20 -0.32 0.93
r 3.06 look_akrack part  -7.04 20.90 11.60  -0.072 0.897 0.435  0.617 0.200 0.761
r 4.06 look_akrack part  -7.04 20.90 11.60  -0.072 0.897 0.435  0.617 0.200 0.761
r 4.062 look_akrack gun  -7.04 15.34 11.60  -0.072 0.897 0.435  0.617 0.200 0.761
r 4.18 look_akfree gun  -9.8 14.6 12.0  -0.072 0.897 0.435  0.617 0.200 0.761
r 4.42 look_akfree gun  -10.2 13.6 10.8  -0.072 0.897 0.435  0.617 0.200 0.761
r 4.70 look_srout gun  -8.8 5.4 5.6  -0.02 0.93 0.36  0.20 -0.32 0.93
r 5.00 grip grip
g 1.06 14  1.5 -1.0
g 2.14 0  0 0
l 1.40 15
l 4.86 13
p 3.18 0
p 3.56 6.5
p 4.10 6.6
p 4.145 4.4
p 4.19 0
s 0.04 Lift 0.95 0
s 1.00 Grip 0.9 0
s 1.34 Grip 0.7 0
s 2.02 Turn 0.9 0
s 3.00 Pat 0.7 0
s 3.30 SW_Dragunov_Bolt 0.85 5 0 .24
s 4.12 SW_Dragunov_Bolt 0.95 5 .26 .3
s 4.94 Pat 0.9 2
s 5.32 Rest 0.95 0

# both sides, and a hard tug at the magazine
look BP_Dragunov turn 0.6
b 0.00  0 0 0  0 0 0
b 0.18  -1.0 0.6 -1.7  -4 3 -5
b 1.04  18.8 -11.2 3.4  24 -48 6
b 1.46  19.4 -11.5 2.8  26 -50 10
b 1.66  18.2 -11.0 1.6  20 -47 7
b 1.84  19.6 -11.5 3.4  27 -50 11
b 2.02  18.4 -11.1 1.9  21 -48 8
b 2.30  19.4 -11.4 3.2  26 -49 9
b 3.16  17.2 -9.8 -0.6  46 22 -46
b 3.68  17.7 -10.2 -1.2  44 28 -54
b 4.08  17.4 -9.9 -0.7  46 24 -49
b 4.90  -0.8 0.2 -1.3  -3 1 3
b 5.30  0 0 0  0 0 0
g 3.22 13  -1.3 1.0
g 4.18 0  0 0
h 0.00 grip grip
h 0.62 grip grip
h 0.90 look_open gun  8.6 24.0 0.0  -.52 .70 .48  .30 -.35 .88
h 1.24 look_loose gun  7.6 17.0 -4.0  -.52 .58 .62  .45 -.44 .78
h 1.42 magsvd gun  4.1 16.2 -2.4  -.52 .58 .62  .45 -.44 .78
h 2.12 magsvd gun  4.1 16.2 -2.4  -.52 .58 .62  .45 -.44 .78
h 2.34 look_loose gun  8.0 18.0 -3.4  -.52 .58 .62  .45 -.44 .78
h 2.58 look_open gun  8.6 25.0 1.0  -.52 .70 .48  .30 -.35 .88
h 2.88 grip grip
h 5.30 grip grip
l 3.56 14
s 0.04 Lift 0.95 0
s 1.36 Pat 0.8 0
s 1.62 Grip 0.7 -5
s 1.98 Grip 0.6 -4
s 2.40 Turn 0.8 0
s 2.82 Pat 0.9 1
s 3.20 Grip 0.9 0
s 4.82 Rest 0.95 0
)IM"
