# CIC bench evidence

Run one ordered scenario per input. Keep retries, logging modes and
versions separate. For the common eight-step scenario:

```sh
python -I tools/endurance.py res-run.txt --expect idle=300 cycles=100,200 idle=600 calls=10,500 calls=10,500 calls=10,500 usb=30,200 usb=30,200 --gate
```

For a run that also tests 30 mounts, add `plug=30` after the second
`usb=30,200`. Do not remove a failed step from the expected plan.
`--baseline res-before.txt --same-config` is for a single candidate
with independently confirmed matching settings only.

The JSON distinguishes malformed evidence, resource drift and insufficient
endurance. `--gate` returns 1 for a blocked release. Without that option,
exit 0 means the report was produced, not that the build passed.
Simulated I/O cannot prove physical flash writes. This tool cannot
approve a vehicle release on its own.

Seven existing eight-step runs were structurally complete: 100 cycles,
30 simulated calls and 60 simulated USB events **per run**. None demonstrates
1,000 cycles, 500 calls or 12 hours idle. A separate nine-step run recorded
a boot retry and a failed seventh mount despite a final `END ok`. That
run is excluded from successful comparisons, not discarded.

## Audio capture checks

Run `python -I tools/audio_qa.py --synthetic` to check the measurement
pipeline. The generated mono 16 kHz fixture has a 20 ms primary delay
and a second copy 60 ms later. No phone or microphone is involved.

For a private measurement, use `python -I tools/audio_qa.py ref.wav capture.wav`
with synchronized mono 16-bit PCM recordings at the same sample rate.
Use a broadband reference and leave a tail for delayed sound. The result
reports relative delay, gain, clipping and echo. It cannot verify the
phone's negotiated sample rate or certify in-car audio quality.
