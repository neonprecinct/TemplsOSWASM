"""Timed guest cases with private frame and key continuations."""
PEER_FRAMES={"::/Demo/Graphics/Blot","::/Demo/ScrnCodes"}
# 64 loop bodies, the terminal increment and cleanup, then PressAKey.
EVIDENCE={"Blot":66,"ScrnDCodes":2}
# The suite posts its key at 1800 ms. The 64th 33 ms refresh ends at
# 2112 ms. Ten more timer slices let the peer reach the pending key.
KEY_DRAIN_MS={"Blot":330}
