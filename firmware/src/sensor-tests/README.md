# Sensor testing

Standalone hardware tests live in this directory. Run commands from the
`firmware/` project root using PlatformIO Core (or the PlatformIO IDE terminal).
Each test has its own environment in [platformio.ini](../../platformio.ini)
and its own `setup()` and `loop()`. The normal `esp32-s3` build excludes this
entire directory.

**Update this README whenever a sensor test is added or its usage changes.**
Keep the test list, wiring, commands, expected output, and troubleshooting
instructions current in the same change as the test code.

## Available tests

| Sensor | Source | PlatformIO environment |
| --- | --- | --- |
| NAU7802 load cell ADC | [LoadCellTest.cpp](LoadCellTest.cpp) | `loadcell-test` |

## Running a test

Uploading a sensor test replaces the application firmware on the board. No
filesystem upload is needed. Close the serial monitor before uploading; after
opening it, reset the board if startup messages have already passed. If port
auto-detection fails, use `pio device list`, then add `--upload-port <PORT>` to
the upload command and `--port <PORT>` to the monitor command.

## NAU7802 load cell test

Use `loadcell-test` to test the NAU7802 independently of the encoder, Wi-Fi, and
LittleFS. No filesystem upload is needed.

Default wiring is SDA to **GPIO 8**, SCL to **GPIO 9**, with a common ground and
I2C pull-ups to **3.3 V**. Match the ADC breakout's supply requirements. Connect
the load cell excitation and signal wires to the breakout's channel 1 terminals
according to its documentation; wire colours are not standardized. Change
`LOADCELL_SDA_PIN` and `LOADCELL_SCL_PIN` in `platformio.ini` if needed.

```sh
pio run -e loadcell-test
pio run -e loadcell-test -t upload
pio device monitor -e loadcell-test -b 115200
```

Startup scans I2C and expects the unshifted 7-bit address `0x2A`. The
[SparkFun library](https://github.com/sparkfun/SparkFun_Qwiic_Scale_NAU7802_Arduino_Library)
initializes the ADC; the test selects channel 1, gain 128 and 80 samples/s, then
recalibrates the analog front end. Signed raw ADC counts print about ten times
per second. Remove the load and send `t` to average 32 samples as the tare.
Then apply a known mass and send `c<grams>` followed by Enter (for example,
`c100` for 100 grams). Calibration averages 32 samples; subsequent output shows
`mass` in grams alongside raw and net counts. The conversion uses gravity
**9.8036 m/s²**: force in newtons divided by gravity, multiplied by 1000.
Known-mass calibration establishes the ADC counts per newton; gravity alone
cannot convert raw counts to grams. Re-taring preserves this calibration.
`SATURATED` indicates an ADC limit. Tare and calibration are held in RAM and
lost on reset. After a startup error, check wiring and reset to retry.

Use the `esp32-s3` environment for the normal application.

## Adding a sensor test

1. Add a descriptive `.cpp` file here with its own Arduino `setup()` and
   `loop()`. Keep test-specific helpers here too.
2. Add an environment to `platformio.ini` that extends `env:esp32-s3` and
   selects only that test and any helpers it needs. For example:

   ```ini
   [env:example-test]
   extends = env:esp32-s3
   build_src_filter = -<*> +<sensor-tests/ExampleTest.cpp>
   build_flags =
       ${env:esp32-s3.build_flags}
       -DEXAMPLE_SENSOR_PIN=10
   ; Add the sensor's required library and version under lib_deps, if needed.
   ```

3. Keep the normal environment's `-<sensor-tests/>` exclusion. Select source
   files explicitly in each test environment so other tests' `setup()` and
   `loop()` functions are never compiled together.
4. Add the sensor to the table above and a usage section documenting hardware,
   supply voltage, wiring/pins, dependencies, build/upload/monitor commands,
   serial speed, startup behavior, commands, calibration, expected output,
   reset behavior, and troubleshooting.
5. Build the new environment and `esp32-s3`. Run the test on hardware when
   available and record any hardware verification limitations.

## Returning to the application

Close the monitor and upload the normal firmware again:

```sh
pio run -e esp32-s3 -t upload
```

See the [firmware README](../../README.md) for application setup and filesystem
upload instructions.
