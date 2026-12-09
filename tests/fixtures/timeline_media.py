"""Generate small deterministic media for the native timeline decoder, never app assets."""
import struct
import sys
import wave
from pathlib import Path

out = Path(sys.argv[1])
out.mkdir(parents=True, exist_ok=True)
with wave.open(str(out / "levels.wav"), "wb") as audio:
    audio.setparams((2, 2, 8000, 0, "NONE", ""))
    audio.writeframesraw(bytes(122 * 8000 * 4))
    for level in (4096, 28672):
        audio.writeframesraw(struct.pack("<hhhh", level, -level, -level, level) * 4000)
with (out / "shots.y4m").open("wb") as video:
    video.write(b"YUV4MPEG2 W32 H16 F4:1 Ip A1:1 C420jpeg\n")
    for luma in [16] * 4 + [235] * 4:
        video.write(b"FRAME\n" + bytes([luma]) * 512 + bytes([128]) * 256)
