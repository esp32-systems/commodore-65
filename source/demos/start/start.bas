10 rem c65 demos : the menu (start). a letter runs a demo, with dload : in a program,
15 rem the 911210 rom gives ?break in run "name", and dload runs it.
20 background 0:border 11:print "{clr}";
30 w=rwindow(2):b$="":for i=1 to w:b$=b$+" ":next
40 print "{lblu}{rvs on}";b$;"{up}";tab((w-24)/2);"c65 demos : press a key"
50 print:print "{gry2}  a letter runs a demo ; reset (or print screen, then backspace) leaves it.":print
60 for i=1 to 12:read n$,d$:print "  {yel}{rvs on} ";chr$(64+i);" {rvs off}  {wht}";n$;tab(20);"{lgrn}";d$:next
70 print:print "  {yel}{rvs on} q {rvs off}  {wht}basic";tab(20);"{lgrn}leave the menu"
80 getkey k$:if k$="q" then background 6:border 6:print "{clr}{wht}";:end
90 k=asc(k$)-64:if k<1 or k>12 then 80
100 restore:for i=1 to k:read n$,d$:next:print:print "  {wht}loading ";n$;" ..."
105 on k goto 110,120,130,140,150,160,170,180,185,187,190,195
110 dload "keyboard"
120 dload "sound"
130 dload "joystick"
140 dload "mouse"
150 dload "modes"
160 dload "sprites"
170 dload "multiplex"
180 dload "music"
185 dload "blitter"
187 dload "hammer"
190 dload "hello"
195 dload "helloworld"
200 data keyboard,"the key matrix, live"
210 data sound,"the sid's voices and waveforms"
220 data joystick,"both joystick ports"
230 data mouse,"a 1351 mouse in port 1"
240 data modes,"the display modes"
250 data sprites,"sprites, priority, collisions"
260 data multiplex,"24 bouncing balls, by raster"
270 data music,"both sids, all six voices"
275 data blitter,"the dma controller"
277 data hammer,"everything at once"
280 data hello,"a basic program"
290 data helloworld,"the kernal : a base"
