based-connect
=============

If you own a Bose device, you'll know that Bose Connect is not available on
Linux. This program attempts to reverse engineer that app in order to give the
device Linux support.

Usage
-----

./based-connect [options] <address>
	address: The Bluetooth address of the device.

Options:
	-h, --help
		Print the help message.

	-D, --debug
		Print debug logging to stderr. Shows raw packet bytes sent and
		received. Useful when adding support for a new device.

	-n <name>, --name=<name>
		Change the name of the device.

	-c <level>, --noise-cancelling=<level>
		Change the noise cancelling level.
		level: high, low, off

	-o <minutes>, --auto-off=<minutes>
		Change the auto-off time.
		minutes: never, 5, 20, 40, 60, 180

	-l <language>, --prompt-language=<language>
		Change the voice-prompt language.
		language: en, fr, it, de, es, pt, zh, ko, nl, ja, sv

	-v <switch>, --voice-prompts=<switch>
		Change whether voice-prompts are on or off.
		switch: on, off

	-d, --device-status
		Print the device status information. This includes its name, language,
		voice-prompts, auto-off and noise cancelling settings.

	-p <status>, --pairing=<status>
		Change whether the device is pairing.
		status: on, off

	-f, --firmware-version
		Print the firmware version on the device.

	-s, --serial-number
		Print the serial number of the device.

	-b, --battery-level
		Print the battery level of the device as a percent.

	-a, --paired-devices
		Print the devices currently connected to the device.
		!: indicates the current device
		*: indicates other connected devices

	--connect-device=<address>
		Attempt to connect to the device at address.

	--disconnect-device=<address>
		Disconnect the device at address.

	--remove-device=<address>
		Remove the device at address from the pairing list.

	--device-id
		Print the device id followed by the index revision.

Building
--------

Simply run `make -j` to build the program. The executable produced will be
called `based-connect`.

Installing
----------

Run `make install` to install the program. The `PREFIX` and `DESTDIR` variables
are assignable and have the traditional meaning.

Alternatively, if you run Arch Linux, you can download it from the AUR here:

https://aur.archlinux.org/packages/based-connect-git/

Dependencies
------------

* BlueZ
	* bluez-libs on Arch Linux
	* libbluetooth-dev on Debian and Ubuntu

Disclaimer
----------

Originally tested on Bose QuietComfort 35's with firmware 1.3.2, 1.2.9, 1.06
and SoundLink II's with firmware 2.1.1. Partial support for the NC 700 (firmware
1.0.4) has since been added: set operations work, but the NC 700 does not send
confirmation responses so read-back verification is skipped. See
COMPATIBILITY.md for a per-device feature status table.

Todo
----

* Implement "getters" for current headphone state
	* Current status of all setters currently implemented
	* Date of manufacturing
* Get/set volume
* Sidetone / self-voice level (amount of your own voice heard on calls)
* Conversation mode toggle
* Port to MacOS (and maybe Windows)
* Firmware updates?
* Confirm NC 700 noise cancelling packet format and test --noise-cancelling

Firmware Details
----------------

See details.txt for partly reverse engineered but unimplemented (and unknown)
details.

Contributing / Adding Device Support
-------------------------------------

The Bose RFCOMM protocol is proprietary and undocumented. Every command in this
program was found by capturing traffic between the official Bose app and the
headphones. The same technique can be used to find missing commands or add
support for other devices.

Step 1 -- Capture a Bluetooth HCI snoop log
    1. On Android, go to Settings > Developer Options and enable
       "Bluetooth HCI snoop log". (The exact path varies by manufacturer.)
    2. Pair and connect your headphones to the phone.
    3. Open the Bose Music app and exercise the feature you want to reverse
       engineer -- adjust the setting up and down a few times so the packets
       appear clearly in the capture.
    4. Disable the snoop log and pull the file:
           adb pull /sdcard/btsnoop_hci.log
       The path may differ; check your device's developer documentation.

Step 2 -- Analyse with Wireshark
    1. Open btsnoop_hci.log in Wireshark.
    2. Filter for your headphone's MAC address and RFCOMM traffic:
           bluetooth.src == "XX:XX:XX:XX:XX:XX" && btrfcomm
    3. Look for packets that change when you adjust the setting. The byte that
       varies with the slider/toggle is the value; the surrounding fixed bytes
       are the command opcode.
    4. Send commands in both directions at different values to identify the full
       range and confirm direction (phone-to-headphone vs headphone-to-phone).

Step 3 -- Probe with --send-packet
    Once you have candidate bytes from the capture, you can test them directly:
        ./based-connect --send-packet 010302011E ADDRESS
    The raw response bytes are printed to stdout. Run with -D to also see the
    lower-level read/write trace.

Step 4 -- Implement and document
    New commands follow the pattern in based.c: a static get_X / set_X function,
    a new enum or int for the value range, and a CLI option added in main.c.
    Please update COMPATIBILITY.md with the device and firmware version you
    tested on.
