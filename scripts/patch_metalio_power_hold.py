"""Metalio only: honor turnOff after a completed EPDiy waveform."""
from pathlib import Path
Import("env")
p = Path(env.subst("$PROJECT_DIR")) / "freeink-sdk/libs/display/FreeInkDisplay/src/driver/EpdiyDriver.cpp"
s = p.read_text(encoding="utf-8")
marker = "void drawFront(Draw how, bool turnOff = false)"
if marker not in s:
    changes = [
        ("void drawFront(Draw how) {", marker + " {", 1),
        ("  esp_timer_start_once(g_powerOffTimer, kPowerHoldUs);", "  if (turnOff) powerOffLocked();\n  else esp_timer_start_once(g_powerOffTimer, kPowerHoldUs);", 1),
        ("  drawFront(how);", "  drawFront(how, turnOff);", 3),
    ]
    for old, new, count in changes:
        if s.count(old) != count:
            raise RuntimeError("Unexpected EPDiy source: " + old)
        s = s.replace(old, new)
    p.write_text(s, encoding="utf-8")
elif s.count("  drawFront(how, turnOff);") != 3 or "if (turnOff) powerOffLocked();" not in s:
    raise RuntimeError("Incomplete Metalio power hold patch")
