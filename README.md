# GUIDE

## 1. Build source
   - In "~/eCall" folder, use command:
     `./build.sh `

   - If all libs already exist, the source is ready to build

### For Tools/Commander using when testing: 
   - Before building, you need to run python file ~/eCall/Tools/Commander/src/gen.py to auto-gen file ~/eCall/Tools/Commander/src/CMakeLists.txt 
     `python3 gen.py` 
   - In folder "~/eCall/Tools/Commander" there is a CMakeLists.txt, use command: 
     `cd ~/eCall/Tools/Commander`
     `mkdir build`                          
     `cd build` 
     `cmake ..`                              
     `make` 

## 2. How to run source code 

   - Before running the executable file in step 1. How to build, need to run servicemanager: 
        `cd ~/eCall/Services/servicemanager` 
        `make`
        `./project.sh insmod` 
        `sudo ./servicemanager` 
 
   - For EcallApp, in the terminal screen during build, use the command:
        `cd ~/ecall/output/Apps/EcallApp`
        `sudo ./ECallApp` 

#### 0. Binder command convention (all services)
   - One shared AIDL interface (`Services/Common/ServiceInterface`): `int send_command(int id, String json)` + `register_receiver(IBinder)`,
     receiver callbacks `on_response(id, seq, result, json)` and `on_notify(id, json)`. Ids and result codes: `Services/Common/inc/ServiceDef.h`.
   - `3xx`: needs a response (send_command returns seq > 0), `5xx`: one-way (returns 0), `7xx`: notification, `1xx`: ECallApp internal events.
   - Tens digit = service: `0x` OTA, `1x` Audio, `2x` MQTT, `3x` HMI.
   - Generic commander form: `sudo ./commander <Service> <id> '<json>'`, e.g. `sudo ./commander OtaMgrSrv 301 '{"version":"1.2.0"}'`

#### 1. Audio Service (simulated playback)
   - `sudo ./AudioMgrSrv`
   - Commander:
        `sudo ./commander AudioMgrSrv playAudio ./sample.wav`   (311, response when playback ends)
        `sudo ./commander AudioMgrSrv stopAudio`                (511)
        `sudo ./commander AudioMgrSrv playAudio help`

#### 2. MQTT Service (simulated broker)
   - `sudo ./MqttMgrSrv`
   - Commander:
        `sudo ./commander MqttMgrSrv connect [broker]`          (322)
        `sudo ./commander MqttMgrSrv publishMsd ecall/msd test` (321)
        `sudo ./commander MqttMgrSrv subscribe ecall/callback`  (323)
        `sudo ./commander MqttMgrSrv disconnect`                (521)
        `sudo ./commander MqttMgrSrv inject ecall/callback ok`  (522, test only: emits MQTT_MESSAGE 721)

#### 3. HMI Service
   - `sudo ./HMIMgrSrv`, then type a key + Enter: `s` SOS, `c` cancel (PRE_CALL), `h` hang up (CALL_ACTIVE). Each line is sent as HMI_KEY 731.
   - Commander: `sudo ./commander HMIMgrSrv setLedPattern blink` (531)

#### 4. OTA Service
   - For OtaMgrSrv (UART 115200 8N1 to the MCU, default device `/dev/serial0`):
        `sudo ./OtaMgrSrv` or `sudo ./OtaMgrSrv /dev/ttyAMA1`

   - Commander commands:
        `sudo ./commander OtaMgrSrv otaTrigger <version> [manifest_url]`   (301)
        `sudo ./commander OtaMgrSrv getStatus`                             (302)
        `sudo ./commander OtaMgrSrv otaConfirm <version>`                  (303)
        `sudo ./commander OtaMgrSrv otaAbort`                              (501)
        `sudo ./commander OtaMgrSrv otaTrigger help`

## 3. How to use aidl to generate source code of stub-proxy of IPC Binder 
   - `./build.sh` runs it automatically. Manually: in "~/eCall/Services/Common/ServiceInterface" run
        `make 1_aidl-cpp`
     It generates `inc/ServiceInterface`, `inc/ServiceReceiver` and `src/` (ignored by git) used by every service, ECallApp and commander.

Link refer: 

[AIDL Format](https://android.googlesource.com/platform/system/tools/aidl/+/brillo-m10-dev/docs/aidl-cpp.md)

[aidl-cpp](https://manpages.ubuntu.com/manpages/focal/man1/aidl-cpp.1.html) 

## 4. Not completed items
### 1. Audio
   - Playback is simulated: `AudioMgrSrv` reports AUDIO_STATE after a fixed 2 s delay and plays no sound.
   - `PlayAudio` (ALSA) is compiled into `AudioMgrSrv` but not called; its device is hard-coded to `hw:1,0`.
### 2. MQTT
   - The broker connection is simulated: `MqttMgrSrv` does not use a real MQTT client (mosquitto is not linked).
   - Incoming messages (MQTT_MESSAGE 721) come only from the test command `inject` (522).
### 3. HMI
   - Keys are read from stdin, not from a GPIO button (`utils::Button` is not used by `HMIMgrSrv`).
   - HMI_SET_LED_PATTERN (531) is only logged; no LED is driven (`utils::LedHandle` is not used by `HMIMgrSrv`).
### 4. OTA
   - The OTA trigger source is deferred: nothing calls `ECallApp::request_ota` or `OtaAdapter::abort`, so the target version is always empty (BUG-6 in `platformAI/.ai/Tracking/BugReport_OTA.md`).
   - The fixes for BUG-1 to BUG-5, BUG-7 to BUG-10 and LOG-1 are waiting for a retest on the Pi.
   - The ESP32 firmware and the PC firmware server are not in this repo; the MCU side of `platformAI/.ai/Tracking/OTA_UART_Protocol.md` is only partly implemented.
### 5. Tests
   - There is no unit-test framework. The only automated check is `python3 Tools/esp32_sim.py --selftest`; the Pi-side OTA test plan (`platformAI/.ai/Tracking/OTA_Pi_TestPlan.md`) is manual.

## 5. Note
*Note: install tilix, used to divide the terminal screen for easy*
`sudo apt update`
`sudo apt installl tilix`
[Link refer](https://www.geeksforgeeks.org/how-to-install-tilix-terminal-emulator-in-ubuntu-fedora-arch-linux/)

### For Services/AudioSrv (sample for AudioMgrSrv ): 
*Note: intsall libasound2-dev if not install after*
`sudo apt-get install -y libasound2-dev`

### For Services/MQTTSrv:
#### Build mosquitto 2.0.18 
[mosquitto 2.0.18](https://github.com/eclipse/mosquitto/tree/v2.0.18)

`git clone https://github.com/eclipse/mosquitto.git`
`cd mosquitto`
`make WITH_CJSON=no WITH_DOCS=no`
`cd src`
`sudo make install`