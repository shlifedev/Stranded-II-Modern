; A scene must release its GPU listeners before EndGraphics closes the device.
; Reopening also detects scene objects retained by a static renderer driver.
AppTitle "Stranded II - graphics lifetime verification"
For iteration=1 To 2
 Graphics3D 320,240,32,2
 If modern_win_borderless()=0 Then RuntimeError "Borderless transition failed"
 If GraphicsWidth()<>320 Or GraphicsHeight()<>240 Then RuntimeError "Borderless changed render resolution"
 SetBuffer BackBuffer()
 camera=CreateCamera()
 cube=CreateCube()
 PositionEntity cube,0,0,5
 RenderWorld
 Flip
 EndGraphics
Next
; Exercise runtime teardown with a live scene as well as explicit EndGraphics.
Graphics3D 320,240,32,2
; Verify LoadBuffer preserves canvas Origin and FreeFont cleans up cleanly.
SetBuffer BackBuffer()
ClsColor 0,0,0
Cls
SaveBuffer BackBuffer(),"origin_check.bmp"
Origin 60,40
If LoadBuffer(BackBuffer(),"origin_check.bmp")=0 Then RuntimeError "LoadBuffer failed"
Color 0,255,0
Plot 0,0
LockBuffer BackBuffer()
pixel=ReadPixelFast(60,40) And $ffffff
UnlockBuffer BackBuffer()
DeleteFile "origin_check.bmp"
If pixel<>$00ff00 Then RuntimeError "LoadBuffer did not restore canvas Origin"
Origin 0,0
For font_iter=1 To 8
 f=LoadFont("C:\Windows\Fonts\cour.ttf",12+(font_iter Mod 4),0,0,0)
 If f<>0 Then
  SetFont f
  Text 4,4,"font"
  FreeFont f
 EndIf
Next
camera=CreateCamera()
RenderWorld
Flip
End
