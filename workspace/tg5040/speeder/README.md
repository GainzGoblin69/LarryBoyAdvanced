# Startup Speeder Upper

Release 2.0.1 of <https://github.com/pvaibhav/nextui-startup-speeder-upper-pak>
(MIT; its third-party parts are listed in THIRD-PARTY.md inside the pak),
unchanged. It cuts the Brick's startup from about 15 seconds to about 2.5.

It works by changing the Brick's internal storage (boot0, the boot package,
the U-Boot environment and the unused recovery partition), not the SD card. So
it is shipped as a tool in Tools and never run by an install or update: the
player starts it, and it asks again after the first fast startup, undoing
everything without a yes.

`workspace/tg5040/install/update.sh` puts it in Tools, leaving a newer version
from Pak Store alone. To move to a new release, read what changed, replace the
file and update SHA256SUMS.
