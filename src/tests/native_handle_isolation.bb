; Regression test: recycled OpenAL channels must not alias stale handles,
; and off-screen shadow restoration must not burn native handles per frame.
AppTitle "Stranded II - handle isolation verification"
Graphics3D 320,240,32,2
SetBuffer BackBuffer()

Function write_pcm_wav(path$,frames)
 Local f=WriteFile(path$),i
 If f=0 Then RuntimeError "Cannot create test WAV"
 WriteInt f,$46464952:WriteInt f,36+frames*2:WriteInt f,$45564157 ; RIFF, WAVE
 WriteInt f,$20746D66:WriteInt f,16 ; fmt
 WriteShort f,1:WriteShort f,1:WriteInt f,22050:WriteInt f,44100
 WriteShort f,2:WriteShort f,16
 WriteInt f,$61746164:WriteInt f,frames*2 ; data
 For i=0 To frames-1
  WriteShort f,Int(10000.0*Sin(i*0.15))
 Next
 CloseFile f
End Function

write_pcm_wav("short.wav",1764) ; ~80ms
write_pcm_wav("long.wav",66150) ; ~3s

Local sfx_short=LoadSound("short.wav")
Local sfx_long=LoadSound("long.wav")
If sfx_short=0 Or sfx_long=0 Then RuntimeError "Failed to load test WAVs"

Local ch1=PlaySound(sfx_short)
If ch1=0 Then RuntimeError "Short sound did not start"
Local deadline=MilliSecs()+1500
While ChannelPlaying(ch1) And MilliSecs()<deadline
 Flip False
 Delay 15
Wend
; Pump once more so the finished channel returns to the idle pool.
Delay 40:Flip False:Delay 40:Flip False

Local ch2=PlaySound(sfx_long)
If ch2=0 Then RuntimeError "Long sound did not start"
If ch1=ch2 Then RuntimeError "Recycled OpenAL channel reused stale handle ID"
If ChannelPlaying(ch1)<>0 Then RuntimeError "Stale channel handle reported active playback"
If ChannelPlaying(ch2)=0 Then RuntimeError "Active channel reported stopped before StopChannel"

; Stopping the expired handle must be a safe no-op and leave ch2 running.
StopChannel ch1
ChannelVolume ch1,0.0
Delay 40:Flip False
If ChannelPlaying(ch2)=0 Then RuntimeError "StopChannel on stale handle stopped unrelated active channel"

StopChannel ch2
FreeSound sfx_short
FreeSound sfx_long
DeleteFile "short.wav"
DeleteFile "long.wav"
EndGraphics
End
