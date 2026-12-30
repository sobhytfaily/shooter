R"HS(
# Fingers of the free hand, and the reloads it leads. Read again while a development build runs.
# shape name body f a n  half f a n : f towards the fingertips, a to the thumb side, n out of the palm, cm from the wrist; the fingers close on the body
#   box, round (axis along a, half = radius length), ball (radius); lean, tilt: degrees; thumb f a n: where its tip goes; curl: twelve fixed angles, index to pinky
shape loose curl 24 34 18  27 38 20  31 40 22  34 40 22  thumb 10.2 2.6 4.4
shape flat curl 6 10 6  7 10 6  8 11 7  9 12 8  spread 3 thumb 7 6.4 2
shape mag box 7.9 0 3.7  2.7 9 1.9 lean -26 thumb 7.4 4.0 5.6
shape magshort box 7.9 0 3.7  2.9 9 1.8 lean -26 thumb 6.8 4.2 5.0
shape stick box 7.6 0 3.2  1.53 9 1.53 lean -26 thumb 7.6 3.2 5.2
shape drum round 7.4 0 5.6  3.8 5 3.8 lean -33 thumb 6.4 5.8 4.6
shape slide box 7.6 0 3.0  1.5 9 1.5 thumb 5.6 3.4 4.6
# the slide of a pistol from its upper left edge: over the top and down the far side
shape pistolslide box 7.4 0 3.5  1.3 9 1.7 roll 35 thumb 5.2 2.4 5.3
shape glslide curl 44 33 21 45 43 28 41 46 30 31 41 26 thumb 7.5 4.0 3.2
shape glover curl 6 30 18  5 30 18  4 28 17  3 26 16  spread 2 thumb 5.8 6.4 3.0
shape knob curl 29 41 25  63 67 40  85 79 46  83 82 48  thumb 11.1 2.4 6.0
shape knobopen curl 14 24 15  50 56 33  70 68 40  70 72 42  thumb 10.4 5.0 4.6
# a shell on its way: it lies on two fingers, the thumb behind its base; all the way in, the pads against the belly of the gun
shape shell round 12.38 0.37 4.72  1.07 2.8 1.07 curl 9 10 8  16 21 14  16 20 13  21 24 16  thumb 9.5 -0.8 5.3
shape shellin curl 2 8 7  17 19 13  19 22 15  23 23 16  thumb 9.5 -0.5 4.5
shape rocket round 7.4 0 3.3  1.7 9 1.7 thumb 8.0 2.6 5.2
shape belt box 12.6 1.2 4.4  1.6 3 0.8 thumb 11.2 2.4 3.4
# on a ladder and at the bomb
shape rung curl 30 58 34  34 62 36  36 64 38  38 62 38  thumb 9 3.6 5.2
shape steady curl 12 20 12  14 22 14  17 26 16  20 28 18  spread 3 thumb 8.4 5.2 3.0
shape type curl 8 16 10  44 62 40  52 68 44  56 68 44  thumb 8.6 3.0 4.6
shape hook curl 12 62 40  12 66 42  12 66 42  14 64 40  thumb 8 5.2 3.4
shape box box 9.4 0 6.4  4.6 6 4.4 thumb 7.0 6.0 5.0
shape bolt ball 9.6 3.0 3.6  1.15 1.15 1.15 thumb 8.6 4.4 4.0
shape grenade ball 7.6 0.4 4.9  3.2 3.2 3.2 thumb 8.2 4.6 6.0

# track gun: share of the reload, shape, ... ; grip = the fingers as they lie on the gun
track BP_LMG 0 grip 0.03 grip 0.07 hook 0.19 hook 0.235 box 0.60 box 0.617 flat 0.64 flat 0.68 belt 0.775 belt 0.80 flat 0.845 flat 0.90 loose 0.955 grip
track BP_Glock 0 grip 0.010 grip 0.05 loose 0.22 loose 0.25 stick 0.495 stick 0.54 loose 0.58 loose 0.62 glover 0.636 glover 0.660 glslide 0.752 glslide 0.775 glover 0.80 glover 0.84 loose 0.895 loose 0.945 grip
track BP_shotgun 0 grip 0.03 loose 0.14 loose 0.17 shell 0.355 shell 0.389 shellin 0.405 shellin 0.46 loose 0.50 loose 0.53 shell 0.688 shell 0.722 shellin 0.738 shellin 0.79 loose 0.89 grip

# roll: degrees about the thumb axis
# turn gun: share, fingers, thumb, moved by: another turn of the hand in a gun's own reload; no numbers = as it was made. at = this very place on the gun, on = a place that rides on its slide
turn BP_LMG 0
turn BP_LMG 0.03
turn BP_LMG 0.075 -.52 .58 .62  -.586 -.768 .227
turn BP_LMG 0.20 -.52 .58 .62  -.586 -.768 .227
turn BP_LMG 0.26
turn BP_LMG 0.64
turn BP_LMG 0.68 -.52 .58 .62  -.586 -.768 .227
turn BP_LMG 0.86 -.52 .58 .62  -.586 -.768 .227
turn BP_LMG 0.93
# beat of a gun with its own reload: on top of its own, in shares
beat BP_LMG 0.06 0 0 0  0 0 0
beat BP_LMG 0.13 7 2 -8  -9 0 0
beat BP_LMG 0.185 8 2 -9  -10 0 0
beat BP_LMG 0.245 0 0 0  0 0 0
beat BP_LMG 0.755 0 0 0  0 0 0
beat BP_LMG 0.795 8 2 -9  -10 0 0
beat BP_LMG 0.845 1 0 -1  0 0 0
beat BP_LMG 0.88 0 0 0  0 0 0
# the shells go in through the port under the receiver, 13.5 to 19 cm along the gun
# at: this very place on the gun, instead of so much from where the hand was made to be
turn BP_shotgun 0
turn BP_shotgun 0.012
turn BP_shotgun 0.045 -.45 .85 .15  .75 .40 .35
turn BP_shotgun 0.115 -.45 .85 .15  .75 .40 .35
turn BP_shotgun 0.19
turn BP_shotgun 0.300 -.626 .735 .261  .780 .598 .186  2.3 9.9 0.3 at
turn BP_shotgun 0.318 -.626 .735 .261  .780 .598 .186  2.2 10.2 0.6 at
turn BP_shotgun 0.352 -.626 .735 .261  .780 .598 .186  1.92 12.1 2.0 at
turn BP_shotgun 0.389 -.623 .764 .168  .782 .598 .176  1.72 13.73 3.82 at
turn BP_shotgun 0.403 -.623 .764 .168  .782 .598 .176  1.72 13.85 3.86 at
turn BP_shotgun 0.48
turn BP_shotgun 0.545
turn BP_shotgun 0.633 -.626 .735 .261  .780 .598 .186  2.3 9.9 0.3 at
turn BP_shotgun 0.651 -.626 .735 .261  .780 .598 .186  2.2 10.2 0.6 at
turn BP_shotgun 0.685 -.626 .735 .261  .780 .598 .186  1.92 12.1 2.0 at
turn BP_shotgun 0.722 -.623 .764 .168  .782 .598 .176  1.72 13.73 3.82 at
turn BP_shotgun 0.736 -.623 .764 .168  .782 .598 .176  1.72 13.85 3.86 at
turn BP_shotgun 0.84

turn BP_Glock 0 -0.316 0.924 0.217  0.246 -0.141 0.959  0.195 4.741 -1.094 at
turn BP_Glock 0.04 -0.321 0.942 0.094  0.225 -0.021 0.974  1.817 5.609 -1.895 at
turn BP_Glock 0.075 -0.379 0.924 -0.048  0.129 0.104 0.986  5.237 4.482 -5.757 at
turn BP_Glock 0.115 -0.477 0.876 0.07  0.1 -0.025 0.995  7.865 0.234 -14.327 at
turn BP_Glock 0.16 -0.586 0.792 0.171  0.152 -0.1 0.983  9.602 -5.873 -24.287 at
turn BP_Glock 0.20 -0.625 0.747 0.227  0.174 -0.15 0.973  10.065 -9.277 -30.291 at
turn BP_Glock 0.26
turn BP_Glock 0.43
turn BP_Glock 0.475 -0.64 0.723 0.259  0.189 -0.178 0.966  0.906 -2.298 -10.191 at
turn BP_Glock 0.488 -0.64 0.723 0.259  0.189 -0.178 0.966  0.906 -2.298 -10.091 at
turn BP_Glock 0.515 -0.657 0.687 0.312  0.174 -0.264 0.949  2.951 -2.973 -12.976 at
turn BP_Glock 0.545 -0.702 0.564 0.434  0.142 -0.486 0.862  7.999 -3.118 -9.599 at
turn BP_Glock 0.58 -0.771 0.326 0.548  0.123 -0.767 0.629  11.886 -1.829 -0.389 at
turn BP_Glock 0.61 -0.821 0.097 0.563  0.135 -0.925 0.356  9.365 0.915 10.74 at
turn BP_Glock 0.635 -0.844 -0.04 0.534  0.156 -0.973 0.173  2.01 2.785 13.082 at
turn BP_Glock 0.657 -0.851 -0.084 0.519  0.164 -0.98 0.111  0.376 2.728 8.446 on
turn BP_Glock 0.745 -0.851 -0.084 0.519  0.164 -0.98 0.111  0.376 2.728 8.446 on
turn BP_Glock 0.754 -0.851 -0.084 0.519  0.164 -0.98 0.111  0.376 -0.051 8.446 at
turn BP_Glock 0.775 -0.833 -0.016 0.553  0.143 -0.972 0.187  -1.413 -2.31 11.811 at
turn BP_Glock 0.805 -0.742 0.248 0.623  0.091 -0.883 0.46  3.656 -3.666 13.506 at
turn BP_Glock 0.84 -0.56 0.616 0.554  0.1 -0.613 0.784  10.699 -1.145 8.075 at
turn BP_Glock 0.875 -0.398 0.844 0.36  0.18 -0.313 0.932  9.228 4.531 0.591 at
turn BP_Glock 0.905 -0.333 0.909 0.25  0.23 -0.178 0.957  3.816 6.199 -1.486 at
turn BP_Glock 0.935 -0.316 0.924 0.217  0.246 -0.141 0.959  0.195 4.741 -1.094 at

# mag gun: middle of the held magazine from its bone (X left, Y barrel, Z up), shape, fingers, thumb
mag BP_AK 0 3.8 -8.6 mag  -.52 .58 .62  .45 -.44 .78
mag BP_AssualtRifle 0 -0.5 -7.7 magshort  -.52 .58 .62  .45 -.44 .78
mag BP_SMG 0 0.18 -6.84 stick  -.52 .58 .62  .45 -.44 .78
mag BP_Pistol 0 -1.62 -8.64 stick  -.52 .58 .62  .45 -.44 .78
mag BP_SniperRifle 0 0 -11.2 magshort  -.52 .58 .62  .45 -.44 .78
mag BP_GranadeLuncher 0 0 0 drum  -.75 .5 .2  .48 .77 -.13

# load gun: the magazine comes out, is home, and (when it drops by itself) the new one is in the hand
# key gun: second, shape, place: grip | mag, off the seat x y z and turned about x y z | free, palm x y z, fingers, thumb. key+ empty only, key- not empty
# beat gun: second, the gun forward right up, pitch yaw roll.  part gun: bone, then second, cm along the barrel, degrees.  rack gun: right hand on the knob from, to, x y z, roll
load BP_AK 0.515 1.635
key BP_AK 0.00 grip grip
key BP_AK 0.30 loose mag 5 1 -2
key BP_AK 0.45 mag mag 0 0 0
key BP_AK 0.515 mag mag 0 0 0
key BP_AK 0.60 mag mag 0 3.5 -4 20 0 0
key BP_AK 0.74 mag mag 2.5 2 -16 26 0 0
key BP_AK 1.00 mag mag 10 -8 -38 10 0 0
key BP_AK 1.20 mag mag 7 -2 -30 18 0 0
key BP_AK 1.42 mag mag 1.2 3.4 -11 26 0 0
key BP_AK 1.53 mag mag 0 2.6 -4 20 0 0
key BP_AK 1.635 mag mag 0 0 0
key BP_AK 1.70 mag mag 0 0 0
key BP_AK 1.80 loose mag 4 3 -2
key BP_AK 2.02 grip grip
key+ BP_AK 2.34 grip grip
beat BP_AK 0.00 0 0 0  0 0 0
beat BP_AK 0.32 0.9 -0.3 2.2  1 0 0
beat BP_AK 0.46 0.8 -0.3 2.1  0.3 0 0.5
beat BP_AK 0.56 0.7 -0.3 1.8  -1 0.2 1.2
beat BP_AK 0.71 0.8 -0.3 2.1  0.4 0 0.2
beat BP_AK 0.96 0.8 -0.4 2.1  0.1 0.2 0.8
beat BP_AK 1.22 0.8 -0.4 2.2  0.3 -0.3 1.4
beat BP_AK 1.46 0.8 -0.3 2.2  0.2 0 0.8
beat BP_AK 1.61 0.8 -0.3 2.1  -0.4 0 0.8
beat BP_AK 1.69 0.9 -0.2 2.7  1.5 0 -0.4
beat- BP_AK 1.84 0.7 -0.3 1.8  0.6 0 0
beat- BP_AK 2.02 0 0 0  0 0 0
beat+ BP_AK 1.80 1.6 -1 2.6  2 -3 -18
beat+ BP_AK 1.94 2 -2 1  2 -6 -44
beat+ BP_AK 2.04 -0.5 -2 1  5 -5 -42
beat+ BP_AK 2.12 2 -2 0.5  1 -6 -38
beat+ BP_AK 2.34 0 0 0  0 0 0
part+ BP_AK Slide_Bone 1.945 0 0 2.02 -5.9 0 2.05 -5.9 0 2.08 0 0
rack+ BP_AK 1.92 2.07 -3.2 17.0 10.9 46

load BP_AssualtRifle 0.515 1.59
key BP_AssualtRifle 0.00 grip grip
key BP_AssualtRifle 0.30 loose mag 5 1 -2
key BP_AssualtRifle 0.45 magshort mag 0 0 0
key BP_AssualtRifle 0.515 magshort mag 0 0 0
key BP_AssualtRifle 0.66 magshort mag 0.5 -0.8 -14 -4 0 0
key BP_AssualtRifle 1.00 magshort mag 10 -8 -38 8 0 0
key BP_AssualtRifle 1.20 magshort mag 7 -4 -30 14 0 0
key BP_AssualtRifle 1.42 magshort mag 0.3 -0.6 -12 6 0 0
key BP_AssualtRifle 1.59 magshort mag 0 0 0
key BP_AssualtRifle 1.64 magshort mag 0 0 0
key- BP_AssualtRifle 1.80 loose mag 4 3 -2
key- BP_AssualtRifle 2.16 grip grip
key+ BP_AssualtRifle 1.76 flat free 7.7 9.9 5.4  0 .86 .5  0 -.5 .86
key+ BP_AssualtRifle 1.88 flat free 3.1 11.2 8.1  0 .86 .5  0 -.5 .86
key+ BP_AssualtRifle 1.92 flat free 2.9 11.2 8.1  0 .86 .5  0 -.5 .86
key+ BP_AssualtRifle 2.02 loose free 6.7 16.2 6.3  -.3 .9 .2  .1 -.2 .95
key+ BP_AssualtRifle 2.20 grip grip
beat BP_AssualtRifle 0.00 0 0 0  0 0 0
beat BP_AssualtRifle 0.32 1.8 -0.7 5.1  1.5 0 0
beat BP_AssualtRifle 0.46 1.8 -0.7 5.3  1.1 0 0.2
beat BP_AssualtRifle 0.56 1.7 -0.6 5  0 0.2 0.8
beat BP_AssualtRifle 0.71 1.8 -0.6 5.3  0.9 0 0
beat BP_AssualtRifle 0.96 1.8 -0.7 5.2  0.6 0.2 0.8
beat BP_AssualtRifle 1.20 1.8 -0.8 5.3  0.8 -0.3 1.4
beat BP_AssualtRifle 1.42 1.8 -0.7 5.3  0.6 0 0.8
beat BP_AssualtRifle 1.56 1.8 -0.6 5.2  0.2 0 0.8
beat BP_AssualtRifle 1.64 1.9 -0.5 5.8  1.8 0 -0.3
beat- BP_AssualtRifle 1.80 1.2 -0.4 3.0  0.7 0 -8
beat- BP_AssualtRifle 1.98 0 0 0  0 0 -10
beat+ BP_AssualtRifle 1.78 1.2 0 3.4  0.8 0.4 -2.5
beat+ BP_AssualtRifle 1.89 0.4 0.8 2.5  0.4 1.6 -6
beat+ BP_AssualtRifle 1.94 0.5 0.6 2  -0.3 1 -4
beat+ BP_AssualtRifle 2.18 0 0 0  0 0 0

load BP_SMG 0.065 1.0 0.42
key BP_SMG 0.00 grip grip
key BP_SMG 0.24 loose free 9 0 -15  -.52 .58 .62  .45 -.44 .78
key BP_SMG 0.42 stick mag 9 -6 -32 10 0 0
key BP_SMG 0.60 stick mag 7 -4 -25 12 0 0
key BP_SMG 0.80 stick mag 0.2 -0.4 -13 4 0 0
key BP_SMG 0.86 stick mag 0.1 -0.2 -11.6 2 0 0
key BP_SMG 1.00 stick mag 0 0 0
key BP_SMG 1.05 stick mag 0 0 0
key- BP_SMG 1.14 loose mag 4 3 -1
key- BP_SMG 1.30 grip grip
key+ BP_SMG 1.15 loose free 9.5 3.5 4  -.60 .60 .53  -.2 -.6 .6
key+ BP_SMG 1.26 knobopen free 7.77 8.74 10.42  -0.72 0.68 -0.14  -0.21 -0.02 0.98
key+ BP_SMG 1.315 knob free 6.22 8.12 9.16  -0.653 0.754 -0.066  -0.181 -0.035 0.983
key+ BP_SMG 1.34 knob free 6.22 8.12 9.16  -0.653 0.754 -0.066  -0.181 -0.035 0.983
key+ BP_SMG 1.43 knob free 6.22 3.42 9.16  -0.653 0.754 -0.066  -0.181 -0.035 0.983
key+ BP_SMG 1.475 knobopen free 8.3 3.1 10.6  -0.69 0.72 -0.10  -0.20 -0.03 0.98
key+ BP_SMG 1.57 loose free 8.6 7.5 4.5  -.60 .55 .58  -.05 -.55 .82
key+ BP_SMG 1.74 grip grip
beat BP_SMG 0.00 0 0 0  0 0 0
beat BP_SMG 0.13 2 -1 7.4  12 0 -6
beat BP_SMG 0.24 2.8 -1.2 8.6  10.5 0 -4
beat BP_SMG 0.42 2.8 -1.2 7.6  8.5 0 -1
beat BP_SMG 0.62 2.6 -1.5 7.0  6.5 0.8 3
beat BP_SMG 0.80 2.8 -1.6 7.9  9.5 -1 3.5
beat BP_SMG 0.95 2.7 -1.2 7.2  7.5 0 0
beat BP_SMG 1.04 2.8 -1.2 9.8  14.5 0 -5
beat- BP_SMG 1.14 2 -0.8 5.4  6 0 -2
beat- BP_SMG 1.30 0 0 0  0 0 0
beat+ BP_SMG 1.13 1.6 -1.8 7.4  14 -2 -18
beat+ BP_SMG 1.28 0 -3.8 5.4  30 -4 -66
beat+ BP_SMG 1.34 0.4 -4 4.8  33 -4 -72
beat+ BP_SMG 1.43 -1.4 -3.8 5.4  38 -5 -75
beat+ BP_SMG 1.50 1 -3.4 3.6  25 -3 -60
beat+ BP_SMG 1.60 -0.4 -1.2 0.6  6 -1 -18
beat+ BP_SMG 1.74 0 0 0  0 0 0
part+ BP_SMG b_gun_shelleject 1.34 0 0 1.43 -5.5 0 1.45 -5.5 0 1.48 0 0
)HS" R"HS(
load BP_Pistol 0.06 1.33 0.50
key BP_Pistol 0.00 grip grip
key BP_Pistol 0.05 grip grip
key BP_Pistol 0.28 loose free 9 -2 -18  -.52 .58 .62  .45 -.44 .78
key BP_Pistol 0.50 stick mag 9 -8 -30 14 0 0
key BP_Pistol 0.80 stick mag 6 -5 -24 16 0 0
key BP_Pistol 1.12 stick mag 0.2 -0.8 -12 4 0 0
key BP_Pistol 1.33 stick mag 0 0 0
key BP_Pistol 1.40 stick mag 0 0 0
key BP_Pistol 1.49 loose mag 4 1 -1
key BP_Pistol 1.72 grip grip
beat BP_Pistol 0.00 0 0 0  0 0 0
beat BP_Pistol 0.14 1.2 -1.8 6.6  17 -3 -4
beat BP_Pistol 0.26 0.8 -1.9 6.2  12 -3.6 0
beat BP_Pistol 0.50 0.8 -1.8 5.9  10 -3 3
beat BP_Pistol 0.76 0.6 -2.1 5.2  7 -4.2 7
beat BP_Pistol 1.02 1 -2.2 6.2  11 -2.6 5.5
beat BP_Pistol 1.26 0.9 -1.8 5.4  8 -3 2.5
beat BP_Pistol 1.38 0.8 -1.2 8.3  19 -2 -4
beat- BP_Pistol 1.48 1 -1.2 6  12 -2 -1
beat+ BP_Pistol 1.51 1.6 -1.4 5.8  11 -4 4
beat+ BP_Pistol 1.565 3.4 -1.2 3.4  1.5 -3 -2
beat- BP_Pistol 1.70 0 0 0  0 0 0
beat+ BP_Pistol 1.76 0 0 0  0 0 0
part+ BP_Pistol Slide_Bone 0 0 0 0.05 -3.8 0 1.522 -3.8 0 1.55 0 0

load BP_SniperRifle 0.56 1.47
key BP_SniperRifle 0.00 grip grip
key BP_SniperRifle 0.34 loose mag 5 1 -3
key BP_SniperRifle 0.50 magshort mag 0 0 0
key BP_SniperRifle 0.56 magshort mag 0 0 0
key BP_SniperRifle 0.72 magshort mag 0.5 -0.5 -13 -3 0 0
key BP_SniperRifle 0.84 magshort mag 7 -7 -33 6 0 0
key BP_SniperRifle 0.93 magshort mag 10 -10 -54 10 0 0
key BP_SniperRifle 1.10 magshort mag 10 -10 -54 14 0 0
key BP_SniperRifle 1.21 magshort mag 6 -5 -31 12 0 0
key BP_SniperRifle 1.34 magshort mag 0.2 -0.5 -11 6 0 0
key BP_SniperRifle 1.47 magshort mag 0 0 0
key BP_SniperRifle 1.52 magshort mag 0 0 0
key BP_SniperRifle 1.63 loose mag 4 3 -2
key BP_SniperRifle 1.88 grip grip
key BP_SniperRifle 2.56 grip grip
beat BP_SniperRifle 0.00 0 0 0  0 0 -20
beat BP_SniperRifle 0.10 0 0 0.3  0 0 -17
beat BP_SniperRifle 0.34 0.5 -0.3 2.0  1 0 -7
beat BP_SniperRifle 0.50 0.5 -0.3 1.9  0.3 0 -3
beat BP_SniperRifle 0.61 0.4 -0.2 1.6  -1 0.2 -2
beat BP_SniperRifle 0.80 0.5 -0.2 1.9  0.4 0 -3
beat BP_SniperRifle 1.04 0.4 -0.3 1.8  0 0.2 -2
beat BP_SniperRifle 1.26 0.5 -0.3 1.9  0.3 -0.2 -1.5
beat BP_SniperRifle 1.44 0.5 -0.3 1.8  -0.3 0 -2
beat BP_SniperRifle 1.53 0.6 -0.2 2.3  1.2 0 -3
beat BP_SniperRifle 1.70 0.8 -0.6 1.6  1 -1.5 -20
beat BP_SniperRifle 1.84 1.2 -1 0.8  1 -3 -38
beat BP_SniperRifle 2.02 0.7 -1 0.6  2 -3 -37
beat BP_SniperRifle 2.22 1.1 -1 0.5  1 -3 -37
beat BP_SniperRifle 2.48 0.5 -0.4 0.2  0 -1.5 -27
beat BP_SniperRifle 2.64 0 0 0  0 0 -22
part BP_SniperRifle Ammo 1.80 0 0 1.89 0 58 1.94 0 58 2.04 -8 58 2.125 -8 58 2.215 0 58 2.24 0 58 2.33 0 0
rack BP_SniperRifle 1.80 2.34 -4.6 4.6 10.6 52
push BP_SniperRifle 2.02 2.13 0.72 0.84 look_srpalm  -4.0 4.9 10.2 0.3  -5.72 5.10 10.09  -0.466 0.793 0.393  0.024 -0.415 0.909  -0.78 -0.10 -0.39

load BP_GranadeLuncher 0.46 1.74
key BP_GranadeLuncher 0.00 grip grip
key BP_GranadeLuncher 0.28 loose mag 5 0 -4
key BP_GranadeLuncher 0.41 drum mag 0 0 0
key BP_GranadeLuncher 0.46 drum mag 0 0 0
key BP_GranadeLuncher 0.62 drum mag 1 0 -9 0 0 0
key BP_GranadeLuncher 1.02 drum mag 9 -10 -34 10 0 0
key BP_GranadeLuncher 1.30 drum mag 6 -4 -24 10 0 0
key BP_GranadeLuncher 1.58 drum mag 0.4 0 -8 2 0 0
key BP_GranadeLuncher 1.74 drum mag 0 0 0
key BP_GranadeLuncher 1.80 drum mag 0 0 0
key BP_GranadeLuncher 1.92 loose mag 5 2 -3
key BP_GranadeLuncher 2.15 grip grip
beat BP_GranadeLuncher 0.00 0 0 0  0 0 0
beat BP_GranadeLuncher 0.10 -0.6 0.2 -1.5  -3 0.4 2
beat BP_GranadeLuncher 0.32 0.6 -0.5 2.8  1.5 -0.4 0
beat BP_GranadeLuncher 0.43 0.3 -0.4 2.2  0 0 0
beat BP_GranadeLuncher 0.53 -0.3 -0.3 0.4  -4 0.3 3.5
beat BP_GranadeLuncher 0.75 0.7 -0.4 3.2  2.5 0 -2
beat BP_GranadeLuncher 1.05 0 -0.8 1.5  -1.8 0.6 3
beat BP_GranadeLuncher 1.42 0.6 -1 2.9  1.2 -1.2 4
beat BP_GranadeLuncher 1.70 0.3 -0.4 1.7  -1.5 0 1.5
beat BP_GranadeLuncher 1.80 0.9 -0.3 4.4  5.5 0 -3
beat BP_GranadeLuncher 1.93 0.5 -0.2 1.8  1 0 -1
beat BP_GranadeLuncher 2.13 0 0 0  0 0 0

# the Desert Eagle: two kilos of steel. The magazine drops, the new one goes home hard, and on an empty one the hand comes over the slide, pulls it off its catch and lets it go
shape stickbig box 7.7 0 3.4  2.9 9 1.75 lean -26 thumb 7.2 3.8 5.4
mag BP_DesertEagle 0 -0.85 -8.2 stickbig  -.52 .58 .62  .45 -.44 .78
load BP_DesertEagle 0.10 1.44 0.56
key BP_DesertEagle 0.00 grip grip
key BP_DesertEagle 0.06 grip grip
key BP_DesertEagle 0.32 loose free 9 -2 -18  -.52 .58 .62  .45 -.44 .78
key BP_DesertEagle 0.56 stickbig mag 9 -8 -30 14 0 0
key BP_DesertEagle 0.88 stickbig mag 6 -5 -24 16 0 0
key BP_DesertEagle 1.18 stickbig mag 0.3 -1.0 -12 5 0 0
key BP_DesertEagle 1.29 stickbig mag 0.1 -0.6 -9.6 2 0 0
key BP_DesertEagle 1.44 stickbig mag 0 0 0
key BP_DesertEagle 1.51 stickbig mag 0 0 0
key- BP_DesertEagle 1.62 loose mag 4 1 -1
key- BP_DesertEagle 1.88 grip grip
key+ BP_DesertEagle 1.60 loose mag 5 0 -1
key+ BP_DesertEagle 1.73 glover free 9.8 0.2 9.4  -.821 .097 .563  .135 -.925 .356
key+ BP_DesertEagle 1.83 glover free 2.6 -1.6 13.6  -.844 -.040 .534  .156 -.973 .173
key+ BP_DesertEagle 1.91 glslide free 0.8 -2.9 9.6  -.851 -.084 .519  .164 -.980 .111
key+ BP_DesertEagle 1.95 glslide free 0.8 -2.9 9.6  -.851 -.084 .519  .164 -.980 .111
key+ BP_DesertEagle 2.04 glslide free 0.8 -4.0 9.6  -.851 -.084 .519  .164 -.980 .111
key+ BP_DesertEagle 2.09 glover free 0.0 -5.6 11.4  -.833 -.016 .553  .143 -.972 .187
key+ BP_DesertEagle 2.18 glover free 5.0 -4.4 11.6  -.742 .248 .623  .091 -.883 .460
key+ BP_DesertEagle 2.29 loose free 10.7 -1.1 7.6  -.56 .616 .554  .1 -.613 .784
key+ BP_DesertEagle 2.40 loose free 8.8 4.2 0.4  -.398 .844 .360  .180 -.313 .932
key+ BP_DesertEagle 2.55 grip grip
beat BP_DesertEagle 0.00 0 0 0  0 0 0
beat BP_DesertEagle 0.17 1.0 -1.8 6.4  15 -3 -6
beat BP_DesertEagle 0.32 0.7 -1.9 5.8  10 -3.4 -1
beat BP_DesertEagle 0.58 0.7 -1.8 5.4  8 -3 3
beat BP_DesertEagle 0.86 0.4 -2.1 4.8  5.5 -4.2 8
beat BP_DesertEagle 1.12 0.9 -2.2 5.8  9 -2.6 6.5
beat BP_DesertEagle 1.36 0.7 -1.8 4.7  5 -3 2.5
beat BP_DesertEagle 1.50 0.7 -1.2 8.4  20 -2 -5
beat- BP_DesertEagle 1.62 0.9 -1.2 6.2  12 -2 -2
beat- BP_DesertEagle 1.88 0 0 0  0 0 0
beat+ BP_DesertEagle 1.64 1.6 -1.6 6.2  9 -5 -4
beat+ BP_DesertEagle 1.86 3.0 -2.4 4.6  3 -9 -14
beat+ BP_DesertEagle 1.96 3.4 -2.5 4.4  2 -9 -15
beat+ BP_DesertEagle 2.05 1.6 -2.2 4.9  5 -8 -15
beat+ BP_DesertEagle 2.13 4.4 -1.8 3.2  -3 -5 -9
beat+ BP_DesertEagle 2.28 1.2 -0.8 2.2  3 -2 -3
beat+ BP_DesertEagle 2.55 0 0 0  0 0 0
part+ BP_DesertEagle Slide_Bone 0 -5.86 0 1.95 -5.86 0 2.04 -6.3 0 2.055 -6.3 0 2.09 0 0

# the Dragunov: a short magazine, rocked in like the AK's, and its bolt stands open on an empty one: the right hand pulls the handle off its catch and lets it go
shape magsvd box 7.9 0 3.6  2.9 9 1.6 lean -26 thumb 7.4 4.0 5.6
mag BP_Dragunov 0 0.9 -6.7 magsvd  -.52 .58 .62  .45 -.44 .78
load BP_Dragunov 0.56 1.70
key BP_Dragunov 0.00 grip grip
key BP_Dragunov 0.32 loose mag 5 1 -2
key BP_Dragunov 0.48 magsvd mag 0 0 0
key BP_Dragunov 0.56 magsvd mag 0 0 0
key BP_Dragunov 0.65 magsvd mag 0 3.0 -3.4 18 0 0
key BP_Dragunov 0.80 magsvd mag 2.5 2 -14 24 0 0
key BP_Dragunov 1.06 magsvd mag 10 -8 -36 10 0 0
key BP_Dragunov 1.26 magsvd mag 7 -2 -28 18 0 0
key BP_Dragunov 1.48 magsvd mag 1.0 3.0 -10 24 0 0
key BP_Dragunov 1.59 magsvd mag 0 2.3 -3.4 18 0 0
key BP_Dragunov 1.70 magsvd mag 0 0 0
key BP_Dragunov 1.77 magsvd mag 0 0 0
key BP_Dragunov 1.88 loose mag 4 3 -2
key BP_Dragunov 2.12 grip grip
key+ BP_Dragunov 2.90 grip grip
beat BP_Dragunov 0.00 0 0 0  0 0 0
beat BP_Dragunov 0.16 -0.4 0.1 -0.8  -1.5 0.2 1
beat BP_Dragunov 0.36 0.9 -0.3 2.3  1.2 0 0
beat BP_Dragunov 0.50 0.8 -0.3 2.1  0.3 0 0.5
beat BP_Dragunov 0.61 0.6 -0.3 1.6  -1.4 0.2 1.4
beat BP_Dragunov 0.78 0.8 -0.3 2.2  0.5 0 0.2
beat BP_Dragunov 1.04 0.8 -0.4 2.1  0.1 0.2 0.8
beat BP_Dragunov 1.30 0.8 -0.4 2.2  0.3 -0.3 1.4
beat BP_Dragunov 1.54 0.8 -0.3 2.2  0.2 0 0.8
beat BP_Dragunov 1.67 0.7 -0.3 1.9  -0.8 0 1
beat BP_Dragunov 1.76 0.9 -0.2 2.9  1.9 0 -0.6
beat- BP_Dragunov 1.92 0.7 -0.3 1.8  0.6 0 0
beat- BP_Dragunov 2.12 0 0 0  0 0 0
beat+ BP_Dragunov 1.90 0.8 -0.4 2.2  0.8 -0.2 -0.5
beat+ BP_Dragunov 2.22 3.4 -3.6 3.4  4 -4 -52
beat+ BP_Dragunov 2.36 2.9 -3.7 3.2  4.8 -3.8 -54
beat+ BP_Dragunov 2.49 2.2 -3.7 3.5  6 -3.6 -52
beat+ BP_Dragunov 2.57 3.9 -3.3 2.6  2.2 -4 -49
beat+ BP_Dragunov 2.72 2.2 -2.0 1.8  1.2 -2.3 -28
beat+ BP_Dragunov 2.92 0 0 0  0 0 0
part+ BP_Dragunov Slide_Bone 0 -6.16 0 2.34 -6.16 0 2.46 -6.95 0 2.49 -6.95 0 2.525 0 0
rack+ BP_Dragunov 2.28 2.50 -3.13 20.4 11.5 46
)HS"
