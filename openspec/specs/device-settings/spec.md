# device-settings Specification

## Overview

Device Settings is the RDK middleware that abstracts the Device Settings HAL (`libds-hal` / `libdshal`) for audio output ports, video output ports, displays, video devices, front panel, HDMI input and composite input.

## Purpose

Give in-process (`libds`) and IARM clients a single abstraction over the Device Settings HAL. Required by `openspec validate` alongside the template's Overview.

## Description

It ships as three libraries: `libds` (in-process C++ API), `libdshalcli` (IARM RPC client) and `libdshalsrv` (IARM RPC server, bus name `DSMgr`). Thunder plugins and other RDK services consume it either by linking `libds` directly or through IARM calls and events.

## Requirements

### Requirement: Reference-counted manager lifecycle

The system SHALL expose `device::Manager::Initialize()` and `device::Manager::DeInitialize()` as a reference-counted lifecycle. Only the first `Initialize()` call SHALL initialize the HAL and load configuration, and only the `DeInitialize()` call that brings the count to zero SHALL tear down. The counter SHALL be protected by a process-wide mutex.

#### Scenario: First initialization

- **WHEN** `Manager::Initialize()` is called and the initialization count is 0
- **THEN** the HAL and device configuration are initialized and the count becomes 1

#### Scenario: Subsequent initialization

- **WHEN** `Manager::Initialize()` is called and the count is greater than 0
- **THEN** the count is incremented and no HAL initialization is repeated

#### Scenario: Partial deinitialization

- **WHEN** `Manager::DeInitialize()` is called and the count is greater than 1 after decrement
- **THEN** no resources are released

#### Scenario: Final deinitialization

- **WHEN** `Manager::DeInitialize()` brings the count to 0
- **THEN** video device, video port and audio port configuration and the frame-rate map are released, and `dsVideoDeviceTerm`, `dsVideoPortTerm`, `dsAudioPortTerm`, `dsDisplayTerm` are called in that order

### Requirement: Ordered HAL initialization with retry

On first initialization the system SHALL initialize HAL modules in the order `dsDisplayInit`, `dsAudioPortInit`, `dsVideoPortInit`, `dsVideoDeviceInit`, then load device capabilities. Each HAL init call SHALL be retried when it does not return `dsERR_NONE`, waiting 100 ms between attempts, for up to 25 retries after the first attempt.

#### Scenario: Transient HAL failure

- **WHEN** a HAL init call fails and succeeds on a later retry
- **THEN** initialization continues with the next module

#### Scenario: Persistent HAL failure

- **WHEN** a HAL init call still fails after all retries
- **THEN** `Manager::Initialize()` throws `device::Exception` carrying the HAL error code, the initialization count is decremented back, and later modules are not initialized

### Requirement: Platform configuration loading from the HAL library

The system SHALL load platform capabilities (audio ports, video ports and resolutions, video devices, front panel indicators and text displays) by `dlopen`ing the HAL library and resolving its exported configuration symbols with `dlsym`. If the library cannot be opened, or not every symbol of a group resolves, that group SHALL fall back to the built-in static configuration. The library handle SHALL be closed after loading.

#### Scenario: All symbols resolved

- **WHEN** the HAL library opens and all symbols of a capability group resolve (for example `kAudioConfigs`, `kAudioPorts`, `kAudioConfigs_size`, `kAudioPorts_size`)
- **THEN** the dynamic configuration is used for that group

#### Scenario: Library missing or symbols incomplete

- **WHEN** `dlopen` fails or any symbol of a group is missing
- **THEN** a warning or error is logged and the static configuration is used for that group

### Requirement: Host singleton and port discovery

The system SHALL provide `device::Host::getInstance()` returning the single `Host`. `Host` SHALL list and look up video output ports, audio output ports and video devices by name or id, and SHALL provide the default video and audio port names. Lookups with an unknown name or id SHALL throw `IllegalArgumentException`.

#### Scenario: Enumerate ports

- **WHEN** a client calls `Host::getVideoOutputPorts()` or `Host::getAudioOutputPorts()`
- **THEN** all physically present ports are returned regardless of port state, or an empty list if none exist

#### Scenario: Unknown port

- **WHEN** a client requests a port by a name or id that does not exist
- **THEN** `IllegalArgumentException` is thrown

### Requirement: Host system queries

`Host` SHALL provide preferred sleep mode get/set and available sleep modes, CPU temperature, HAL version, host EDID bytes, SoC id from the SDK, current audio format, sink Dolby Atmos capability, MS12 configuration type, and associated-audio-mixing, fader control, primary language and secondary language accessors. `Host::setPowerMode()` and `Host::getPowerMode()` SHALL throw `UnsupportedOperationException`.

#### Scenario: Power mode via Host API

- **WHEN** a client calls `Host::setPowerMode()` or `Host::getPowerMode()`
- **THEN** `UnsupportedOperationException` is thrown

### Requirement: Audio output port control

`device::AudioOutputPort` SHALL support: enable/disable and connection state; mute; volume level, gain and dB with min/max/optimal; audio delay and delay offset; supported and current encoding, compression and stereo mode (including stereo auto); ARC types, SAD and ARC enablement; loop-thru; and MS12 and Dolby features (dialog enhancement, Dolby volume, intelligent equalizer, volume leveller, bass enhancer, surround virtualizer and decoder, DRC, MI steering, graphic equalizer, audio profiles, audio ducking, Atmos output mode, LE config, per-feature reset). Setters that accept a persist flag SHALL persist the value by default.

#### Scenario: Unsupported encoding

- **WHEN** a client sets an encoding, compression or stereo mode that is not defined for the port type
- **THEN** `IllegalArgumentException` is thrown

#### Scenario: Stereo mode persistence

- **WHEN** `setStereoMode(mode)` is called without an explicit persist flag
- **THEN** the mode is persisted for that port

### Requirement: Video output port control

`device::VideoOutputPort` SHALL support: enable/disable, enabled/active/display-connected state; getting and setting resolution (with optional persistence and EDID override); default resolution; display and EDID access; HDCP enable and status, protocol, receiver protocol and current protocol; HDR capabilities, force-disable HDR, force HDR mode, output-HDR query and reset to SDR; forced 4K disable; preferred color depth; and video EOTF, matrix coefficients, color space, color depth and quantization range. HAL failures SHALL be surfaced as `device::Exception` carrying the HAL error code.

#### Scenario: Set resolution

- **WHEN** a client calls `VideoOutputPort::setResolution(name)` with a supported resolution
- **THEN** the HAL resolution is changed and persisted unless `persist` is false

#### Scenario: HAL error

- **WHEN** an underlying HAL call returns a non-success code
- **THEN** a `device::Exception` with that code is thrown

### Requirement: Display and EDID parsing

`VideoOutputPort::Display` SHALL expose display aspect ratio, EDID bytes and parsed EDID data, surround capability and mode, and SHALL allow setting ALLM, AVI content type and AVI scan information. The system SHALL parse EDID with the bundled EDID parser.

#### Scenario: Read EDID

- **WHEN** a client reads EDID bytes from a connected display
- **THEN** the raw bytes are returned and the parsed fields are available through the display accessors

### Requirement: Video device and DFC control

`device::VideoDevice` SHALL support setting and getting the DFC (zoom) mode by object, name or id, listing supported DFCs, setting the platform DFC, HDR capabilities, force-disable HDR, FRF mode, and getting/setting the display frame rate. An unknown DFC name or id SHALL throw `IllegalArgumentException`.

#### Scenario: Set zoom

- **WHEN** a client sets a DFC supported by the device
- **THEN** the HAL zoom is applied and a zoom-settings event is published

### Requirement: Front panel indicators and text display

The system SHALL expose front panel LED indicators (state, brightness and brightness levels, color by supported color or RGB value, blink) and front panel text displays (text, scroll, time/clock with 12-hour or 24-hour format, text brightness). `dsFPInit()` SHALL be attempted up to 20 times with a 50 ms delay between attempts when `FrontPanelConfig` is first obtained. An unknown indicator name SHALL throw `IllegalArgumentException`.

#### Scenario: Indicator color

- **WHEN** a client sets an indicator color from its supported color list
- **THEN** the color is applied and persisted unless `toPersist` is false

#### Scenario: Bad indicator name

- **WHEN** a client requests an indicator that is not configured
- **THEN** `IllegalArgumentException` is thrown

### Requirement: HDMI input and composite input

`device::HdmiInput` SHALL support: number of inputs, status, port selection, video scaling, zoom mode, audio pause/resume, current video mode, EDID version and bytes, SPD info, ALLM and VRR support/status, supported game features, AV latency, HDMI version and ARC port id. `device::CompositeInput` SHALL support number of inputs, status, port selection and video scaling. These modules SHALL be available only when built with `HAS_HDMI_IN_SUPPORT` and `HAS_COMPOSITE_IN_SUPPORT` respectively, and HAL failures SHALL be thrown as `device::Exception`.

#### Scenario: HDMI input unsupported at build time

- **WHEN** the component is built without `HAS_HDMI_IN_SUPPORT`
- **THEN** HDMI input RPC handlers and events are not provided

### Requirement: Event listener registration

`Host` SHALL allow clients to register and unregister listeners by name for HDMI input, composite input, display, video device, video output port, audio output port and display-device events. Listener callbacks SHALL cover HDMI-in hotplug, signal status, status, video mode, ALLM, AVI content type, VRR and AV latency; composite-in hotplug, signal status, status and video mode; display RX sense and HDMI hotplug; frame-rate pre/post change; zoom settings; resolution pre/post change; HDCP status; video format; audio-out hotplug, mode, level, format, port state, Atmos capability, associated audio mixing, fader control, primary and secondary language. Events SHALL be delivered through `IarmImpl` on the IARM event dispatch thread, and multiple listeners for the same event SHALL be notified sequentially in registration order.

#### Scenario: Register listener

- **WHEN** a client registers an `IAudioOutputPortEvents` listener
- **THEN** the corresponding IARM event handlers are registered against owner `DSMgr` if not yet registered

#### Scenario: Event from wrong owner

- **WHEN** an IARM event arrives with an owner other than `DSMgr`
- **THEN** it is logged as an error and not delivered to listeners

### Requirement: IARM RPC server

The RPC server library SHALL register IARM calls under bus name `DSMgr` for audio, display, video device, video port, front panel, HDMI input, composite input and host operations (call names of the form `ds<Operation>`, for example `dsGetAudioPort`, `dsSetResolution`, `dsSetFPText`, `dsHdmiInSelectPort`, `dsGetCPUTemperature`). Each handler SHALL execute the corresponding HAL operation, return its result in the IARM parameter structure, and map HAL results to an IARM result. The RPC client library SHALL provide matching `ds*` functions that marshal to these calls.

#### Scenario: Remote get

- **WHEN** an IARM client invokes `dsGetAudioPort` on `DSMgr`
- **THEN** the server returns the audio port handle for the requested type and index

#### Scenario: Event publication

- **WHEN** the HAL reports a state change such as HDMI hotplug, HDCP status, resolution change or audio format update
- **THEN** the server broadcasts the matching `IARM_BUS_DSMGR_EVENT_*` event on `DSMgr`

### Requirement: Published IARM events

The system SHALL define and publish these `DSMgr` events: `RES_PRECHANGE`, `RES_POSTCHANGE`, `ZOOM_SETTINGS`, `HDMI_HOTPLUG`, `AUDIO_MODE`, `HDCP_STATUS`, `RX_SENSE`, `HDMI_IN_HOTPLUG`, `HDMI_IN_SIGNAL_STATUS`, `HDMI_IN_STATUS`, `HDMI_IN_VIDEO_MODE_UPDATE`, `HDMI_IN_ALLM_STATUS`, `HDMI_IN_VRR_STATUS`, `HDMI_IN_AVI_CONTENT_TYPE`, `HDMI_IN_AV_LATENCY`, `COMPOSITE_IN_HOTPLUG`, `COMPOSITE_IN_SIGNAL_STATUS`, `COMPOSITE_IN_STATUS`, `COMPOSITE_IN_VIDEO_MODE_UPDATE`, `TIME_FORMAT_CHANGE`, `AUDIO_LEVEL_CHANGED`, `AUDIO_OUT_HOTPLUG`, `AUDIO_FORMAT_UPDATE`, `AUDIO_PRIMARY_LANGUAGE_CHANGED`, `AUDIO_SECONDARY_LANGUAGE_CHANGED`, `AUDIO_FADER_CONTROL_CHANGED`, `AUDIO_ASSOCIATED_AUDIO_MIXING_CHANGED`, `VIDEO_FORMAT_UPDATE`, `DISPLAY_FRAMRATE_PRECHANGE`, `DISPLAY_FRAMRATE_POSTCHANGE`, `AUDIO_PORT_STATE`, `SLEEP_MODE_CHANGED`, `ATMOS_CAPS_CHANGED`.

#### Scenario: Frame rate change

- **WHEN** the display frame rate changes
- **THEN** a pre-change event and a post-change event are published in that order

### Requirement: RPC server startup and HAL ownership

`dsMgr_init()` SHALL detect the RDK profile (`TV` or `STB`) from `/etc/device.properties`, load device configurations (failing with `IARM_RESULT_INVALID_STATE` if that fails), load host persistence, and initialize the server logger. When `DEVICESETTINGS_PLUGIN_ENABLED` is defined at build time, the DeviceSettings plugin SHALL be the sole owner of the HAL: `dsMgr_init()` and every module init in the RPC server SHALL skip HAL initialization and callback registration, and `dsMgr_term()` SHALL skip module termination. Otherwise `dsMgr_init()` SHALL initialize host, display, audio, video port, video device, front panel, host, HDMI input and composite input managers.

#### Scenario: Plugin owns the HAL

- **WHEN** the RPC server is built with `DEVICESETTINGS_PLUGIN_ENABLED`
- **THEN** `dsMgr_init()` does not call any HAL init or register HAL callbacks, so only one process drives the hardware

#### Scenario: Legacy manager owns the HAL

- **WHEN** the RPC server is built without `DEVICESETTINGS_PLUGIN_ENABLED`
- **THEN** `dsMgr_init()` initializes all HAL-facing managers

#### Scenario: Missing profile

- **WHEN** `/etc/device.properties` is missing or has no `RDK_PROFILE`
- **THEN** the profile is `PROFILE_INVALID`, an error is logged, and initialization continues

### Requirement: Setting persistence in the RPC layer

The RPC server SHALL persist user-visible settings (for example `HDMI0.AudioMode`, `HDMI0.colorDepth`, `audio.MS12Profile`, `audio.LEEnable`, `Text.timeformat`, `VideoDevice.DFC`, `Power.Mode`) in a key-value file through `HostPersistence`. The storage path SHALL be `/tmp/mnt/diska3/persistent/ds/hostData` with `HAS_HDD_PERSISTENT`, `/opt/persistent/ds/hostData` with `HAS_FLASH_PERSISTENT`, and `/opt/ds/hostData` otherwise. Defaults SHALL be read from `/etc/hostDataDefault`.

#### Scenario: Persisted value on boot

- **WHEN** the server starts and `hostData` contains a value for a key
- **THEN** that value is used in preference to the default from `/etc/hostDataDefault`

### Requirement: Error reporting

The `libds` API SHALL report errors by exception: `device::Exception` (with HAL error code) for HAL failures and uninitialized-state errors, `IllegalArgumentException` for invalid names, ids or values, and `UnsupportedOperationException` for unsupported operations. The RPC layer SHALL report errors through IARM result codes and the `dsError_t` carried in the parameter structures.

#### Scenario: Invalid argument

- **WHEN** a client passes a value outside the supported set
- **THEN** `IllegalArgumentException` is thrown

### Requirement: Threading model

`libds` SHALL NOT create its own threads. Direct API calls SHALL run synchronously in the caller's thread. HAL callbacks SHALL run on the HAL callback thread and IARM event handlers on the IARM dispatch thread. `IarmImpl` SHALL guard listener lists with per-list mutexes. Each RPC server module SHALL serialize its handlers with a module-level mutex. The only thread created by the RPC server is the audio level persistence thread described under "Audio level persistence thread".

#### Scenario: Concurrent registration

- **WHEN** two threads register listeners for the same event concurrently
- **THEN** both registrations are recorded without corrupting the listener list

#### Scenario: Concurrent RPC calls

- **WHEN** two IARM clients call handlers of the same RPC server module at the same time
- **THEN** the handlers run one after the other under that module's lock

### Requirement: Conditional build features

Optional functionality SHALL be controlled by compile-time flags, including `HAS_HDMI_IN_SUPPORT`, `HAS_COMPOSITE_IN_SUPPORT`, `HAS_SPDIF_SUPPORT`, `HAS_HEADPHONE_SUPPORT`, `HAS_4K_SUPPORT`, `HAS_THERMAL_API`, `HAS_HDCP_CALLBACK`, `HAS_FLASH_PERSISTENT`, `HAS_HDD_PERSISTENT`, `ENABLE_DEEP_SLEEP`, `IGNORE_EDID_LOGIC`, `DS_AUDIO_SETTINGS_PERSISTENCE`, `DSMGR_LOGGER_ENABLED`, `DEVICESETTINGS_PLUGIN_ENABLED`, and region resolution sets `ENABLE_EU_RESOLUTION`, `ENABLE_US_RESOLUTION`, `ENABLE_FLEX2_RESOLUTION`.

#### Scenario: Feature disabled

- **WHEN** a feature flag is not defined at build time
- **THEN** the corresponding code and RPC handlers are excluded from the build

### Requirement: Audio level persistence thread

When built with `DS_AUDIO_SETTINGS_PERSISTENCE`, `dsAudioPortInit` in the RPC server SHALL start one thread that wakes every 3 seconds and persists the cached SPDIF0, HDMI0, SPEAKER0 and HEADPHONE0 audio levels through `HostPersistence` only when they changed since the previous wake-up. If the thread cannot be created, an error SHALL be logged and initialization SHALL continue.

#### Scenario: Level changed

- **WHEN** the cached audio level of a port differs from the last persisted value at wake-up
- **THEN** the new level is persisted under that port's `audio.Level` key

#### Scenario: Thread creation fails

- **WHEN** `pthread_create` fails
- **THEN** an error is logged and audio port initialization still succeeds

### Requirement: Logging

The system SHALL provide a log function per layer: `ds_log` in `libds`, `ds_server_log` in the RPC server and `ds_client_log` in the RPC client. Each SHALL send the formatted message to a callback registered with `DS_RegisterForLog`, `DSServer_RegisterForLog` or `DSClient_RegisterForLog`, and otherwise write to a default sink. `ds_log` SHALL include thread id, level, file, line and function, SHALL write to stderr when no callback is registered, and SHALL return -1 when file name, function or format is null. Messages SHALL be truncated to the fixed buffer size (`MAX_LOG_BUFF`) rather than overflow it. When built with `DSMGR_LOGGER_ENABLED`, `dsServer_Rdklogger_Init` SHALL initialize the RDK logger from `/opt/debug.ini` if it exists and otherwise from `/etc/debug.ini`.

#### Scenario: No callback registered

- **WHEN** `ds_log` is called and no callback is registered
- **THEN** the message is written to stderr with thread id, level, file, line and function

#### Scenario: Null argument

- **WHEN** `ds_log` is called with a null function name, file name or format
- **THEN** it returns -1 and writes nothing

#### Scenario: Debug config override

- **WHEN** `/opt/debug.ini` exists at server start and logging is enabled at build time
- **THEN** the RDK logger is initialized from `/opt/debug.ini` instead of `/etc/debug.ini`

### Requirement: Sleep modes

`device::SleepMode` SHALL represent the sleep modes `LIGHT_SLEEP` and `DEEP_SLEEP`, with `SleepMode::getInstance(id)` returning the instance for a valid id and `SleepMode::getSleepModes()` returning the list of instances. An invalid id SHALL throw `IllegalArgumentException`. `Host::getPreferredSleepMode()` and `Host::setPreferredSleepMode()` SHALL use these modes and the RPC calls `dsGetPreferredSleepMode` and `dsSetPreferredSleepMode`.

#### Scenario: Valid sleep mode id

- **WHEN** a client calls `SleepMode::getInstance` with the id of light or deep sleep
- **THEN** the matching `SleepMode` is returned

#### Scenario: Invalid sleep mode id

- **WHEN** a client calls `SleepMode::getInstance` with an id outside the valid range
- **THEN** `IllegalArgumentException` is thrown

### Requirement: RPC server device configuration

On `dsLoadConfigs()` the RPC server SHALL load audio port, video port and video device configuration from the HAL library named by `RDK_DSHAL_NAME` (default `libdshal.so`) using the same symbol lookup as `libds`, copy it into server-owned memory through `dsLoadAudioOutputPortConfig`, `dsLoadVideoOutputPortConfig` and `dsLoadVideoDeviceConfig`, expose it through the `_dsGet*Configs` accessors, and release it in `dsFreeConfig`. When a configuration group cannot be loaded from the library, the loader SHALL be called with no dynamic configuration so that static defaults are used. The server SHALL log a full dump of each configuration only when the file `/opt/dsMgrDumpDeviceConfigs` exists.

#### Scenario: Dump enabled

- **WHEN** `/opt/dsMgrDumpDeviceConfigs` exists while a configuration is loaded
- **THEN** the configuration is written to the log

#### Scenario: Dump disabled

- **WHEN** `/opt/dsMgrDumpDeviceConfigs` does not exist
- **THEN** only a message that dumping is disabled is logged

#### Scenario: Free on shutdown

- **WHEN** `dsMgr_term()` runs
- **THEN** `dsFreeConfig()` releases the copied audio, video port and video device configuration, and an error result is returned as `IARM_RESULT_INVALID_STATE` if it fails

### Requirement: IARM proxy and load-time hooks

`device::IARMProxy::getInstance()` SHALL return a process-wide instance. `registerPowerEventHandler` and `UnRegisterPowerEventHandler` SHALL be accepted but have no effect. `libds` SHALL NOT run any initialization at library load or unload time; initialization SHALL happen only through `Manager::Initialize()`.

#### Scenario: Power event handler registration

- **WHEN** a client registers a power event handler on `IARMProxy`
- **THEN** the call returns and no handler is installed

#### Scenario: Library load

- **WHEN** a process loads `libds`
- **THEN** no HAL or IARM initialization takes place until `Manager::Initialize()` is called

### Requirement: Security controls

The system SHALL: accept IARM events only from owner `DSMgr`; allow exactly one process to drive the HAL, selected by `DEVICESETTINGS_PLUGIN_ENABLED`; format log messages into fixed-size buffers with `vsnprintf`; serialize RPC handlers per module with a mutex; skip a persistence write when the new value equals the stored value; and keep a `tmpDB` backup copy of the persistence file before each modification and use it for recovery when loading.

#### Scenario: Spoofed event owner

- **WHEN** an event handler is invoked with an owner other than `DSMgr`
- **THEN** the event is rejected and logged as an error

#### Scenario: Persistence recovery

- **WHEN** the persistence file is damaged but the `tmpDB` backup exists
- **THEN** the properties are loaded from the backup


## Architecture / Design

- `libds` is the in-process C++ API. Clients link it directly and call `device::Manager`, `device::Host` and the port, device, front panel, HDMI input and composite input classes, which call the HAL.
- `libdshalsrv` is the IARM RPC server. It owns the HAL in legacy mode and publishes events on the `DSMgr` bus.
- `libdshalcli` is the IARM RPC client that marshals `ds*` calls to the server.
- HAL ownership is selected at build time with `DEVICESETTINGS_PLUGIN_ENABLED`: when defined, the DeviceSettings plugin is the sole owner of the HAL and the RPC server skips HAL init and callback registration.
- `libds` creates no threads; the RPC server creates one optional audio level persistence thread; see "Threading model" and "Audio level persistence thread".

```
 Thunder plugins / services
     |  link               |  IARM calls / events (DSMgr)
     v                     v
   libds  <------------  libdshalcli ---> libdshalsrv
     |                                        |
     +------------------+---------------------+
                        v
                  Device Settings HAL
```

### Subsystem view

```
 +-------------------------------- libds (namespace device) -----------------------------+
 | Manager --> Host --+--> AudioOutputPortConfig --> AudioOutputPortType --> AudioOutputPort|
 |  (init/term)       +--> VideoOutputPortConfig --> VideoOutputPortType --> VideoOutputPort|
 |                    |                                            \--> Display / EDID     |
 |                    +--> VideoDeviceConfig --> VideoDevice --> VideoDFC                  |
 |                    +--> FrontPanelConfig --> FrontPanelIndicator / FrontPanelTextDisplay|
 |                    +--> HdmiInput, CompositeInput                                       |
 |                    +--> SleepMode, IARMProxy                                            |
 | IarmImpl (IARM event handlers) --> listener interfaces registered on Host               |
 | dslogger (ds_log)                                                                       |
 +-----------------------------------------------------------------------------------------+
 +--------------- libdshalsrv ---------------+      +----------- libdshalcli ------------+
 | dsMgr (init/term, profile)                |      | ds* client functions per subsystem |
 | dsAudio dsDisplay dsVideoPort dsVideoDevice|     | dsclientlogger                     |
 | dsFPD dsHdmiIn dsCompositeIn dsHost        |     +------------------------------------+
 | *Config loaders, dsConfigs, hostPersistence|
 | dsserverlogger                             |
 +-------------------------------------------+
```

### Initialization flow

```
 Manager::Initialize
   |-- count == 0 ? --no--> count++ and return
   v yes
   dsDisplayInit -> dsAudioPortInit -> dsVideoPortInit -> dsVideoDeviceInit   (each: retry 25 x 100 ms)
   |
   loadDeviceCapabilities: dlopen(RDK_DSHAL_NAME) -> dlsym config symbols
   |      (any group incomplete -> static config for that group)
   v
   Audio/Video port/Video device/Front panel config load  -->  Active
```

### Component to code map

| Component | Classes / functions | Files |
|---|---|---|
| Manager | `Manager::Initialize`, `DeInitialize`, `load`, `loadDeviceCapabilities` | `ds/manager.cpp`, `ds/include/manager.hpp` |
| Host | `Host`, event listener interfaces | `ds/host.cpp`, `ds/include/host.hpp` |
| Audio | `AudioOutputPort`, `AudioOutputPortType`, `AudioOutputPortConfig`, `AudioEncoding`, `AudioCompression`, `AudioStereoMode` | `ds/audioOutputPort*.cpp`, `ds/audioEncoding.cpp`, `ds/audioCompression.cpp`, `ds/audioStereoMode.cpp` |
| Video port and display | `VideoOutputPort`, `Display`, `VideoOutputPortType`, `VideoOutputPortConfig`, `VideoResolution`, `PixelResolution`, `AspectRatio`, `FrameRate`, `StereoScopicMode`, EDID parser | `ds/videoOutputPort*.cpp`, `ds/videoResolution.cpp`, `ds/pixelResolution.cpp`, `ds/aspectRatio.cpp`, `ds/frameRate.cpp`, `ds/stereoScopicMode.cpp`, `ds/edid-parser.cpp` |
| Video device | `VideoDevice`, `VideoDeviceConfig`, `VideoDFC` | `ds/videoDevice*.cpp`, `ds/videoDFC.cpp` |
| Front panel | `FrontPanelConfig`, `FrontPanelIndicator`, `FrontPanelTextDisplay` | `ds/frontPanel*.cpp` |
| HDMI and composite input | `HdmiInput`, `CompositeInput` | `ds/hdmiIn.cpp`, `ds/compositeIn.cpp` |
| Sleep, IARM proxy, logging | `SleepMode`, `IARMProxy`, `ds_log` | `ds/sleepMode.cpp`, `ds/iarmProxy.cpp`, `ds/init.cpp`, `ds/dslogger.cpp` |
| IARM events in libds | `IarmImpl` | `ds/iarm/IarmImpl.cpp` |
| RPC server core | `dsMgr_init`, `dsMgr_term`, `dsLoadConfigs`, `HostPersistence` | `rpc/srv/dsMgr.c`, `rpc/srv/dsConfigs.c`, `rpc/srv/hostPersistence.cpp`, `rpc/srv/dsPluginOwnership.h` |
| RPC server handlers | `_ds*` handlers and `ds*Mgr_init` / `_term` per subsystem | `rpc/srv/dsAudio.c`, `dsDisplay.c`, `dsVideoPort.c`, `dsVideoDevice.c`, `dsFPD.c`, `dsHdmiIn.c`, `dsCompositeIn.c`, `dsHost.cpp` |
| RPC server config loaders | `dsLoad*Config`, `_dsGet*Configs`, `ds*ConfigFree` | `rpc/srv/dsAudioConfig.c`, `dsVideoPortConfig.c`, `dsVideoDeviceConfig.c` |
| RPC client | `ds*` client functions | `rpc/cli/*.c`, `rpc/cli/dsHost.cpp` |
| Loggers | `ds_server_log`, `ds_client_log` | `rpc/srv/dsserverlogger.c`, `rpc/cli/dsclientlogger.c` |

## External Interfaces

- C++ API (`libds`): `device::Manager`, `device::Host`, `AudioOutputPort`, `VideoOutputPort` (and `Display`), `VideoDevice`, `FrontPanelIndicator`, `FrontPanelTextDisplay`, `HdmiInput`, `CompositeInput`, plus the event listener interfaces registered through `Host::Register` / `Host::UnRegister`.
- IARM bus: owner name `DSMgr`; call names of the form `ds<Operation>`; events `IARM_BUS_DSMGR_EVENT_*` as listed in "Published IARM events".
- HAL library: configuration symbols such as `kAudioConfigs`, `kAudioPorts`, `kVideoPortConfigs`, `kResolutionsSettings`, `kVideoDeviceConfigs`, `kFPDIndicatorColors`, `kIndicators`, `kFPDTextDisplays` and their `_size` counterparts, resolved with `dlsym`. The library name is the build-time macro `RDK_DSHAL_NAME`.
- Files: `/etc/device.properties` (`RDK_PROFILE`), `/etc/hostDataDefault`, `hostData` at the path selected by `HAS_HDD_PERSISTENT` / `HAS_FLASH_PERSISTENT`, `/etc/debug.ini` and `/opt/debug.ini`, and `/opt/dsMgrDumpDeviceConfigs` (existence flag).

### Data formats

- Remote call arguments and results are carried in a `ds*Param_t` structure declared in `rpc/include/dsRpc.h` (128 structures). A structure holds the port or device `handle` (`intptr_t`) or type and index, the arguments, and the out values, for example `dsAudioSetMutedParam_t { handle, mute }` and `dsAudioSetStereoModeParam_t { handle, mode, rpcResult, toPersist }`.
- Events carry `IARM_Bus_DSMgr_EventData_t`, a union keyed by event. Payloads:

| Event | Payload field and content |
|---|---|
| `RES_PRECHANGE`, `RES_POSTCHANGE` | `resn { width, height }` |
| `ZOOM_SETTINGS` | `dfc { zoomsettings }` |
| `HDMI_HOTPLUG` | `hdmi_hpd { event }` |
| `AUDIO_MODE` | `Audioport { type, mode }` |
| `HDCP_STATUS` | `hdmi_hdcp { hdcpStatus }` |
| `RX_SENSE` | `hdmi_rxsense { status }` |
| `HDMI_IN_HOTPLUG` | `hdmi_in_connect { port, isPortConnected }` |
| `HDMI_IN_SIGNAL_STATUS` | `hdmi_in_sig_status { port, status }` |
| `HDMI_IN_STATUS` | `hdmi_in_status { port, isPresented }` |
| `HDMI_IN_VIDEO_MODE_UPDATE` | `hdmi_in_video_mode { port, resolution }` |
| `HDMI_IN_ALLM_STATUS` | `hdmi_in_allm_mode { port, allm_mode }` |
| `HDMI_IN_VRR_STATUS` | `hdmi_in_vrr_mode { port, vrr_type }` |
| `HDMI_IN_AVI_CONTENT_TYPE` | `hdmi_in_content_type { port, aviContentType }` |
| `HDMI_IN_AV_LATENCY` | `hdmi_in_av_latency { audio_output_delay, video_latency }` |
| `COMPOSITE_IN_HOTPLUG` | `composite_in_connect { port, isPortConnected }` |
| `COMPOSITE_IN_SIGNAL_STATUS` | `composite_in_sig_status { port, status }` |
| `COMPOSITE_IN_STATUS` | `composite_in_status { port, isPresented }` |
| `COMPOSITE_IN_VIDEO_MODE_UPDATE` | `composite_in_video_mode { port, resolution }` |
| `TIME_FORMAT_CHANGE` | `FPDTimeFormat { eTimeFormat }` |
| `AUDIO_LEVEL_CHANGED` | `AudioLevelInfo { level }` |
| `AUDIO_OUT_HOTPLUG` | `audio_out_connect { portType, uiPortNo, isPortConnected }` |
| `AUDIO_FORMAT_UPDATE` | `AudioFormatInfo { audioFormat }` |
| `AUDIO_PRIMARY_LANGUAGE_CHANGED`, `AUDIO_SECONDARY_LANGUAGE_CHANGED` | `AudioLanguageInfo { audioLanguage[MAX_LANGUAGE_LEN] }` |
| `AUDIO_FADER_CONTROL_CHANGED` | `FaderControlInfo { mixerbalance }` |
| `AUDIO_ASSOCIATED_AUDIO_MIXING_CHANGED` | `AssociatedAudioMixingInfo { mixing }` |
| `VIDEO_FORMAT_UPDATE` | `VideoFormatInfo { videoFormat }` |
| `DISPLAY_FRAMRATE_PRECHANGE`, `DISPLAY_FRAMRATE_POSTCHANGE` | `DisplayFrameRateChange { framerate[20] }` |
| `AUDIO_PORT_STATE` | `AudioPortStateInfo { audioPortState }` |
| `SLEEP_MODE_CHANGED` | `sleepModeInfo { sleepMode }` |
| `ATMOS_CAPS_CHANGED` | `AtmosCapsChange { caps, status }` |

### Remote calls (195 names in `rpc/include/dsRpc.h`)

| Group | Calls | Names |
|---|---|---|
| Audio | 71 | `dsAudioPortInit`, `dsGetAudioPort`, `dsSetStereoMode`, `dsGetStereoMode`, `dsSetStereoAuto`, `dsGetStereoAuto`, `dsGetEncoding`, `dsGetAudioFormat`, `dsSetAudioMute`, `dsIsAudioMute`, `dsIsAudioMSDecode`, `dsIsAudioMS12Decode`, `dsGetSupportedARCTypes`, `dsAudioSetSAD`, `dsAudioEnableARC`, `dsIsAudioPortEnabled`, `dsEnableAudioPort`, `getPortEnablePersistVal`, `setPortEnablePersistVal`, `dsAudioPortTerm`, `dsEnableMS12Config`, `dsEnableLEConfig`, `dsGetLEConfig`, `dsSetAudioDelay`, `dsGetAudioDelay`, `dsGetSinkDeviceAtmosCapability`, `dsSetAudioAtmosOutputMode`, `dsSetAudioDucking`, `dsSetAudioLevel`, `dsGetAudioLevel`, `dsSetAudioGain`, `dsGetAudioGain`, `dsSetAudioCompression`, `dsGetAudioCompression`, `dsSetDialogEnhancement`, `dsGetDialogEnhancement`, `dsSetDolbyVolumeMode`, `dsGetDolbyVolumeMode`, `dsSetIntelligentEqualizerMode`, `dsGetIntelligentEqualizerMode`, `dsGetVolumeLeveller`, `dsSetVolumeLeveller`, `dsGetBassEnhancer`, `dsSetBassEnhancer`, `dsIsSurroundDecoderEnabled`, `dsEnableSurroundDecoder`, `dsGetDRCMode`, `dsSetDRCMode`, `dsGetSurroundVirtualizer`, `dsSetSurroundVirtualizer`, `dsGetMISteering`, `dsSetMISteering`, `dsSetGraphicEqualizerMode`, `dsGetGraphicEqualizerMode`, `dsGetMS12AudioProfileList`, `dsGetMS12AudioProfile`, `dsSetMS12AudioProfile`, `dsSetMS12SetttingsOverride`, `dsSetAssociatedAudioMixing`, `dsGetAssociatedAudioMixing`, `dsSetFaderControl`, `dsGetFaderControl`, `dsSetPrimaryLanguage`, `dsGetPrimaryLanguage`, `dsSetSecondaryLanguage`, `dsGetSecondaryLanguage`, `dsAudioOutIsConnected`, `dsGetHDMIARCPortId`, `dsGetAudioCapabilities`, `dsGetMS12Capabilities`, `dsSetAudioMixerLevels` |
| Display | 9 | `dsDisplayInit`, `dsGetDisplay`, `dsGetDisplayAspectRatio`, `dsGetEDID`, `dsGetEDIDBytes`, `dsSetAllmEnabled`, `dsSetAVIContentType`, `dsSetAVIScanInformation`, `dsDisplayTerm` |
| Video device | 9 | `dsVideoDeviceInit`, `dsGetVideoDevice`, `dsSetDFC`, `dsGetDFC`, `dsVideoDeviceTerm`, `dsSetFRFMode`, `dsGetFRFMode`, `dsGetCurrentDisframerate`, `dsSetDisplayframerate` |
| Video port | 41 | `dsVideoPortInit`, `dsGetVideoPort`, `dsIsVideoPortEnabled`, `dsIsDisplayConnected`, `dsIsDisplaySurround`, `dsGetSurroundMode`, `dsEnableVideoPort`, `dsSetResolution`, `dsGetResolution`, `dsColorDepthCapabilities`, `dsGetPreferredColorDepth`, `dsSetPreferredColorDepth`, `dsVideoPortTerm`, `dsEnableHDCP`, `dsIsHDCPEnabled`, `dsGetHDCPStatus`, `dsGetHDCPProtocol`, `dsGetHDCPReceiverProtocol`, `dsGetHDCPCurrentProtocol`, `dsIsVideoPortActive`, `dsGetHDRCapabilities`, `dsGetTVHDRCapabilities`, `dsGetSupportedTVResolution`, `dsGetSupportedVideoCodingFormats`, `dsGetVideoCodecInfo`, `dsForceDisableHDR`, `dsSetForceDisable4K`, `dsGetForceDisable4K`, `dsIsOutputHDR`, `dsResetOutputToSDR`, `dsSetHdmiPreference`, `dsGetHdmiPreference`, `dsGetVideoEOTF`, `dsGetMatrixCoefficients`, `dsGetColorDepths`, `dsGetColorSpace`, `dsGetQuantizationRange`, `dsGetCurrentOutputSettings`, `dsSetBackgroundColor`, `dsSetForceHDRMode`, `dsSetAllmEnabled` |
| Front panel | 18 | `dsFPInit`, `dsFPTerm`, `dsSetFPText`, `dsSetFPTime`, `dsSetFPScroll`, `dsSetFPBlink`, `dsGetFPBrightness`, `dsSetFPBrightness`, `dsGetFPState`, `dsSetFPState`, `dsSetFPColor`, `dsGetFPColor`, `dsGetFPTextBrightness`, `dsSetFPTextBrightness`, `dsFPEnableCLockDisplay`, `dsGetTimeFormat`, `dsSetTimeFormat`, `dsSetFPDMode` |
| HDMI input | 23 | `dsHdmiInInit`, `dsHdmiInTerm`, `dsHdmiInGetNumberOfInputs`, `dsHdmiInGetStatus`, `dsHdmiInSelectPort`, `dsHdmiInScaleVideo`, `dsHdmiInSelectZoomMode`, `dsHdmiInPauseAudio`, `dsHdmiInResumeAudio`, `dsHdmiInGetCurrentVideoMode`, `dsGetEDIDBytesInfo`, `dsGetHDMISPDInfo`, `dsSetEdidVersion`, `dsGetEdidVersion`, `dsSetEdid2AllmSupport`, `dsGetEdid2AllmSupport`, `dsGetAllmStatus`, `dsSetVRRSupport`, `dsGetVRRSupport`, `dsGetVRRStatus`, `dsGetSupportedGameFeaturesList`, `dsGetAVLatency`, `dsGetHdmiVersion` |
| Composite input | 6 | `dsCompositeInInit`, `dsCompositeInTerm`, `dsCompositeInGetNumberOfInputs`, `dsCompositeInGetStatus`, `dsCompositeInSelectPort`, `dsCompositeInScaleVideo` |
| Host | 9 | `dsHostInit`, `dsHostTerm`, `dsSetPreferredSleepMode`, `dsGetPreferredSleepMode`, `dsGetCPUTemperature`, `dsGetVersion`, `dsGetSocIDFromSDK`, `dsGetHostEDID`, `dsGetMS12ConfigType` |
| Other | 9 | `dsResetDialogEnhancement`, `dsResetBassEnhancer`, `dsResetSurroundVirtualizer`, `dsResetVolumeLeveller`, `SetStandbyVideoState`, `GetStandbyVideoState`, `SetAvPortState`, `SetLEDStatus`, `SetRebootConfig` |

### Usage examples

| Sample program | Demonstrates |
|---|---|
| `sample/setResolution.cpp` | `VideoOutputPort::setResolution` |
| `sample/getHDCPStatus.cpp` | `VideoOutputPort::getHDCPStatus` |
| `sample/getEDIDBytes.cpp` | `Display::getEDIDBytes` |
| `sample/IsOutputHDR.cpp` | `VideoOutputPort::IsOutputHDR` |
| `sample/setHdmiPreference.cpp` | `VideoOutputPort::SetHdmiPreference` |
| `sample/setAudioMute.cpp` | `AudioOutputPort::setMuted` |
| `sample/setAudioLevel.cpp` | `AudioOutputPort::setLevel` |
| `sample/setZoomSettings.cpp` | `VideoDevice::setDFC` |
| `sample/setFPBrightness.cpp` | `FrontPanelIndicator::setBrightness` |
| `sample/hdmiIn.cpp` | `HdmiInput` |
| `sample/getCPUTemp.cpp` | `Host::getCPUTemperature` |
| `sample/getDSHalVersion.cpp` | `Host::getVersion` |

The samples are built by `sample/Makefile`; for example `sample/getDSHalVersion.cpp` calls `IARM_Bus_Init`, `IARM_Bus_Connect` and `Manager::Initialize()` before using the API.

## Performance

No throughput or latency targets are defined. The following time budgets and behaviors are fixed in code and are the measurable limits of the component:

| Metric | Value | Source |
|---|---|---|
| HAL init retry (display, audio port, video port, video device) | up to 26 attempts, 100 ms wait after each failed attempt, about 2.6 s per module and about 10.4 s for all four | `initializeFunctionWithRetry` in `ds/manager.cpp` |
| Front panel `dsFPInit` retry | up to 20 attempts, 50 ms wait after each failed attempt, about 1 s | `ds/frontPanelConfig.cpp` |
| Audio level persistence cadence | at most one write per port every 3 s, and only when the level changed | `persist_audioLevel_timer_threadFunc` in `rpc/srv/dsAudio.c` |
| Persistence write | skipped when the value is unchanged | `HostPersistence::persistHostProperty` |
| Call model | synchronous and blocking; no queue or worker pool; a slow HAL call blocks the caller | see "Threading model" |
| RPC serialization | one handler at a time per server module | per-module mutex in `rpc/srv` |
| Callback budget | callbacks run on the HAL or IARM thread and must return quickly | see "Threading model" |

No performance tests exist in the repository, and no measured results are recorded.

## Security

### Threat model

| Threat | Where | Control in code | Residual gap |
|---|---|---|---|
| Forged IARM event | `libds` event handlers | `isValidOwner` rejects owners other than `DSMgr` | none known |
| Two processes driving the HAL | legacy dsMgr and DeviceSettings plugin | `DEVICESETTINGS_PLUGIN_ENABLED` makes the plugin the only HAL owner | build-time only; not checked at runtime |
| Malformed or oversized log text | `ds_log`, `ds_server_log`, `ds_client_log` | `vsnprintf` into fixed buffers; `ds_log` rejects null file, function and format | `ds_client_log` passes the formatted text as the format string to `printf` when no callback is set (format-string risk) |
| Tampered or damaged persistence file | `HostPersistence` | `tmpDB` backup copy and recovery on load; defaults from `/etc/hostDataDefault` | file permissions and integrity checks are not set by this component |
| Concurrent handler data races | RPC server | module-level mutex per server module | HAL callbacks and the audio level thread run outside these locks except where code takes `audioLevelMutex` |
| Unauthorized IARM caller | RPC server | none in this component | access control is left to the IARM bus |
| Malformed EDID | `edid-parser.cpp` | EDID verification (`EDID_Verify`, `block_checksum_ok`) | no fuzzing evidence |
| Secret or privileged data | whole component | none stored; no credentials handled | not applicable |

### Security requirements

- Events SHALL be accepted only from owner `DSMgr`.
- Only one process SHALL drive the HAL (see "RPC server startup and HAL ownership").
- Log formatting SHALL use bounded buffers (see "Logging" and "Security controls").
- Persistence SHALL keep a backup and recover from it (see "Security controls").

No security tests or review evidence exist in the repository.

## Versioning & Compatibility

- `Host::getVersion()` returns the HAL version as a 32-bit number: the two most significant bytes are the major version and the two least significant bytes are the minor version. `sample/getDSHalVersion.cpp` shows how to read it.
- Package version: `configure.ac` declares `ds-generic` `1.0`. Releases are tagged `MAJOR.MINOR.PATCH` (for example `1.0.43`, `1.1.0`) and recorded in `CHANGELOG.md` by `auto-changelog`.
- Optional functionality is selected by the compile-time flags listed under "Conditional build features".
- HAL contract: the HAL must provide the Device Settings HAL API and may export the configuration symbols listed under "External Interfaces". Missing symbols fall back to static configuration, so older HALs without a configuration group still work.
- HAL library name is the build-time macro `RDK_DSHAL_NAME` (`libdshal.so` default in `rpc/srv/dsConfigs.c`).
- IARM compatibility: calls are identified by string name and events by the `IARM_Bus_DSMgr_EventId_t` enumeration that ends with `IARM_BUS_DSMGR_EVENT_MAX`. Clients and server must be built from matching `rpc/include` headers because payloads are binary structures.
- Migration path: the 1.1.0 release added the plugin-owned HAL mode ("Disable HAL Inits from Legacy DSMGR"). Moving a platform from the legacy dsMgr to the plugin requires building with `DEVICESETTINGS_PLUGIN_ENABLED`, after which the RPC server no longer initializes the HAL.

## Conformance Testing & Validation

- Manual test programs in `test/` (Boost.Test cases) are built by `test/Makefile` (default targets `testHost` and `testPersistence`; others are commented out in the Makefile) and link `libds` and `libdshalcli` from `install/lib`. They need a HAL and the IARM bus at run time.
- About 43 sample programs in `sample/` exercise individual APIs and are built by `sample/Makefile`.
- CI: `.github/workflows/native_full_build.yml` runs `build_dependencies.sh` and `cov_build.sh` in the `docker-rdk-ci` image on pushes and pull requests. `cov_build.sh` builds the stubs in `stubs/` (`iarm_stubs.cpp`, `powerctrl_stubs.cpp`, `dshal_stubs.c`) and compiles the component with `RDK_DSHAL_NAME="libdshal.so"` and the L1 test framework mocks.
- Criteria: a requirement is validated when its scenarios pass against the HAL stubs, or on a target with the platform HAL for the sample and test programs.

| Test program | Requirement exercised |
|---|---|
| `test/testHost.cpp` | Host singleton and port discovery |
| `test/testPersistence.cpp` | Setting persistence in the RPC layer |
| `test/testConfigAOP.cpp` | Platform configuration loading, audio |
| `test/testConfigVOP.cpp` | Platform configuration loading, video |
| `test/testGetAudioConfig.cpp` | Audio output port control (getters) |
| `test/testSetAudioConfig.cpp` | Audio output port control (setters) |
| `test/testGetVideoOutputPorts.cpp` | Host singleton and port discovery |
| `test/testVideoDevice.cpp` | Platform configuration loading, video device |
| `test/testVideoDisplay.cpp` | Platform configuration loading |
| `test/testFrontPannel.cpp` | Front panel indicators and text display |
| `test/testAopRpc.cpp` | IARM RPC client and server, audio port handle |

The CI result proves the build only; no test results are recorded for the scenarios.

## Covered Code

- ds/aspectRatio.cpp:
    - isValid
    - AspectRatio::getInstance
    - AspectRatio::AspectRatio
    - AspectRatio::~AspectRatio
- ds/audioCompression.cpp:
    - isValid
    - AudioCompression::getInstance
    - AudioCompression::AudioCompression
    - AudioCompression::~AudioCompression
- ds/audioEncoding.cpp:
    - isValid
    - AudioEncoding::getInstance
    - AudioEncoding::AudioEncoding
    - AudioEncoding::~AudioEncoding
- ds/audioOutputPort.cpp:
    - AudioOutputPort::getInstance
    - AudioOutputPort::AudioOutputPort
    - AudioOutputPort::~AudioOutputPort
    - AudioOutputPort::reInitializeAudioOutputPort
    - AudioOutputPort::getType
    - AudioOutputPort::getSupportedEncodings
    - AudioOutputPort::getSupportedCompressions
    - AudioOutputPort::getSupportedStereoModes
    - AudioOutputPort::getEncoding
    - AudioOutputPort::getStereoMode
    - AudioOutputPort::setEnablePort
    - AudioOutputPort::enable
    - AudioOutputPort::disable
    - AudioOutputPort::getEnablePersist
    - AudioOutputPort::setEnablePersist
    - AudioOutputPort::getStereoAuto
    - AudioOutputPort::getGain
    - AudioOutputPort::getDB
    - AudioOutputPort::getMaxDB
    - AudioOutputPort::getMinDB
    - AudioOutputPort::getOptimalLevel
    - AudioOutputPort::getAudioDelay
    - AudioOutputPort::getLevel
    - AudioOutputPort::isLoopThru
    - AudioOutputPort::isMuted
    - AudioOutputPort::isEnabled
    - AudioOutputPort::isConnected
    - AudioOutputPort::setEncoding
    - AudioOutputPort::setCompression
    - AudioOutputPort::setDialogEnhancement
    - AudioOutputPort::setDolbyVolumeMode
    - AudioOutputPort::setIntelligentEqualizerMode
    - AudioOutputPort::setVolumeLeveller
    - AudioOutputPort::setBassEnhancer
    - AudioOutputPort::enableSurroundDecoder
    - AudioOutputPort::setDRCMode
    - AudioOutputPort::setSurroundVirtualizer
    - AudioOutputPort::setMISteering
    - AudioOutputPort::getCompression
    - AudioOutputPort::getDialogEnhancement
    - AudioOutputPort::getDolbyVolumeMode
    - AudioOutputPort::getIntelligentEqualizerMode
    - AudioOutputPort::getVolumeLeveller
    - AudioOutputPort::getBassEnhancer
    - AudioOutputPort::isSurroundDecoderEnabled
    - AudioOutputPort::getDRCMode
    - AudioOutputPort::getSurroundVirtualizer
    - AudioOutputPort::getMISteering
    - AudioOutputPort::getGraphicEqualizerMode
    - AudioOutputPort::setGraphicEqualizerMode
    - AudioOutputPort::getMS12AudioProfile
    - AudioOutputPort::setMS12AudioProfile
    - AudioOutputPort::getMS12AudioProfileList
    - AudioOutputPort::setAssociatedAudioMixing
    - AudioOutputPort::getAssociatedAudioMixing
    - AudioOutputPort::setFaderControl
    - AudioOutputPort::getFaderControl
    - AudioOutputPort::setPrimaryLanguage
    - AudioOutputPort::getPrimaryLanguage
    - AudioOutputPort::setSecondaryLanguage
    - AudioOutputPort::getSecondaryLanguage
    - AudioOutputPort::setStereoMode
    - AudioOutputPort::setAudioDelay
    - AudioOutputPort::setAudioAtmosOutputMode
    - AudioOutputPort::getSinkDeviceAtmosCapability
    - AudioOutputPort::getSupportedARCTypes
    - AudioOutputPort::setSAD
    - AudioOutputPort::enableARC
    - AudioOutputPort::enableLEConfig
    - AudioOutputPort::GetLEConfig
    - AudioOutputPort::enableMS12Config
    - AudioOutputPort::setStereoAuto
    - AudioOutputPort::setDB
    - AudioOutputPort::setGain
    - AudioOutputPort::setLevel
    - AudioOutputPort::setAudioDucking
    - AudioOutputPort::setLoopThru
    - AudioOutputPort::setMuted
    - AudioOutputPort::isAudioMSDecode
    - AudioOutputPort::isAudioMS12Decode
    - AudioOutputPort::getAudioCapabilities
    - AudioOutputPort::getMS12Capabilities
    - AudioOutputPort::resetDialogEnhancement
    - AudioOutputPort::resetBassEnhancer
    - AudioOutputPort::resetSurroundVirtualizer
    - AudioOutputPort::resetVolumeLeveller
    - AudioOutputPort::setMS12AudioProfileSetttingsOverride
    - AudioOutputPort::getHdmiArcPortId
- ds/audioOutputPortConfig.cpp:
    - AudioOutputPortConfig::getInstance
    - AudioOutputPortConfig::getEncoding
    - AudioOutputPortConfig::getCompression
    - AudioOutputPortConfig::getStereoMode
    - AudioOutputPortConfig::getPortType
    - AudioOutputPortConfig::getPort
    - AudioOutputPortConfig::getPorts
    - AudioOutputPortConfig::getSupportedTypes
    - dumpconfig
    - AudioOutputPortConfig::load
    - AudioOutputPortConfig::release
- ds/audioOutputPortType.cpp:
    - isValid
    - AudioOutputPortType::getInstance
    - AudioOutputPortType::AudioOutputPortType
    - AudioOutputPortType::~AudioOutputPortType
    - AudioOutputPortType::getSupportedCompressions
    - AudioOutputPortType::getSupportedEncodings
    - AudioOutputPortType::getSupportedStereoModes
    - AudioOutputPortType::getPorts
    - AudioOutputPortType::getPort
    - AudioOutputPortType::addEncoding
    - AudioOutputPortType::addCompression
    - AudioOutputPortType::addStereoMode
    - AudioOutputPortType::addPort
    - AudioOutputPortType::isModeSupported
- ds/audioStereoMode.cpp:
    - isValid
    - AudioStereoMode::getInstance
    - AudioStereoMode::AudioStereoMode
    - AudioStereoMode::~AudioStereoMode
- ds/compositeIn.cpp:
    - CompositeInput::CompositeInput
    - CompositeInput::~CompositeInput
    - CompositeInput::getInstance
    - CompositeInput::getNumberOfInputs
    - CompositeInput::isPresented
    - CompositeInput::isActivePort
    - CompositeInput::getActivePort
    - CompositeInput::isPortConnected
    - CompositeInput::selectPort
    - CompositeInput::scaleVideo
- ds/dslogger.cpp:
    - DS_RegisterForLog
    - ds_log
- ds/edid-parser.cpp:
    - parse_std_timing
    - parse_monitor_descriptor
    - parse_dtd
    - parse_ext_video
    - parse_colorimetry_block
    - parse_extended_db
    - parse_vendodr_specific_block
    - parse_ext_timing
    - parse_est_timing
    - block_checksum_ok
    - parse_extension_block
    - parse_extension_blocks
    - parse_manufacturer_name
    - parse_product_code
    - parse_serial_number
    - parse_manufacture_week
    - parse_manufacture_year
    - parse_edid_version
    - EDID_Verify
    - EDID_Parse
- ds/frameRate.cpp:
    - isValid
    - initializeFrameRates
    - deinitializeFrameRates
    - FrameRate::getInstance
    - FrameRate::FrameRate
    - FrameRate::~FrameRate
- ds/frontPanelConfig.cpp:
    - FrontPanelConfig::FrontPanelConfig
    - FrontPanelConfig::~FrontPanelConfig
    - FrontPanelConfig::getInstance
    - FrontPanelConfig::getIndicator
    - FrontPanelConfig::fPInit
    - FrontPanelConfig::fPTerm
    - FrontPanelConfig::getColor
    - FrontPanelConfig::getTextDisplay
    - FrontPanelConfig::getColors
    - FrontPanelConfig::getIndicators
    - FrontPanelConfig::getTextDisplays
    - dumpconfig
    - FrontPanelConfig::load
- ds/frontPanelIndicator.cpp:
    - numberToString
    - stringToNumber
    - isColorValid
    - isIndicatorValid
    - FrontPanelIndicator::Color::getInstance
    - FrontPanelIndicator::Color::Color
    - FrontPanelIndicator::Blink::Blink
    - FrontPanelIndicator::getInstance
    - FrontPanelIndicator::FrontPanelIndicator
    - FrontPanelIndicator::~FrontPanelIndicator
    - FrontPanelIndicator::setBrightness
    - FrontPanelIndicator::getState
    - FrontPanelIndicator::setState
    - FrontPanelIndicator::getBrightness
    - FrontPanelIndicator::getBrightnessLevels
    - FrontPanelIndicator::getColorMode
    - FrontPanelIndicator::setBlink
    - FrontPanelIndicator::getColor
    - FrontPanelIndicator::setColor
    - FrontPanelIndicator::getSupportedColors
- ds/frontPanelTextDisplay.cpp:
    - numToStr
    - strToNum
    - isValid
    - FrontPanelTextDisplay::getInstance
    - FrontPanelTextDisplay::FrontPanelTextDisplay
    - FrontPanelTextDisplay::~FrontPanelTextDisplay
    - FrontPanelTextDisplay::setText
    - FrontPanelTextDisplay::enableDisplay
    - FrontPanelTextDisplay::setTextBrightness
    - FrontPanelTextDisplay::getTextBrightness
    - FrontPanelTextDisplay::getTextBrightnessLevels
    - FrontPanelTextDisplay::getTextColorMode
    - FrontPanelTextDisplay::setScroll
    - FrontPanelTextDisplay::getCurrentTimeFormat
    - FrontPanelTextDisplay::setTimeFormat
    - FrontPanelTextDisplay::setTime
    - FrontPanelTextDisplay::setMode
- ds/hdmiIn.cpp:
    - HdmiInput::HdmiInput
    - HdmiInput::~HdmiInput
    - HdmiInput::getInstance
    - HdmiInput::getNumberOfInputs
    - HdmiInput::isPresented
    - HdmiInput::isActivePort
    - HdmiInput::getActivePort
    - HdmiInput::isPortConnected
    - HdmiInput::selectPort
    - HdmiInput::scaleVideo
    - HdmiInput::selectZoomMode
    - getResolutionStr
    - getFrameRateStr
    - getInterlacedStr
    - CreateResolutionStr
    - HdmiInput::getCurrentVideoMode
    - HdmiInput::getCurrentVideoModeObj
    - HdmiInput::getEDIDBytesInfo
    - HdmiInput::getHDMISPDInfo
    - HdmiInput::setEdidVersion
    - HdmiInput::getEdidVersion
    - HdmiInput::setVRRSupport
    - HdmiInput::getVRRSupport
    - HdmiInput::getVRRStatus
    - HdmiInput::getHdmiALLMStatus
    - HdmiInput::getSupportedGameFeatures
    - HdmiInput::getAVLatency
    - HdmiInput::setEdid2AllmSupport
    - HdmiInput::getEdid2AllmSupport
    - HdmiInput::getHdmiVersion
    - HdmiInput::getHDMIARCPortId
- ds/host.cpp:
    - Host::Host
    - Host::~Host
    - Host::getInstance
    - Host::setPowerMode
    - Host::getPowerMode
    - Host::getVideoOutputPorts
    - Host::getAudioOutputPorts
    - Host::getVideoDevices
    - Host::getVideoOutputPort
    - Host::getAudioOutputPort
    - Host::getPreferredSleepMode
    - Host::setPreferredSleepMode
    - Host::getAvailableSleepModes
    - Host::getCPUTemperature
    - Host::getVersion
    - Host::getHostEDID
    - Host::getSocIDFromSDK
    - Host::getAudioPortHandle
    - Host::getCurrentAudioFormat
    - Host::getSinkDeviceAtmosCapability
    - Host::getMS12ConfigDetails
    - Host::setAudioAtmosOutputMode
    - Host::setAssociatedAudioMixing
    - Host::getAssociatedAudioMixing
    - Host::setFaderControl
    - Host::getFaderControl
    - Host::setPrimaryLanguage
    - Host::getPrimaryLanguage
    - Host::setSecondaryLanguage
    - Host::getSecondaryLanguage
    - Host::isHDMIOutPortPresent
    - Host::getDefaultVideoPortName
    - Host::getDefaultAudioPortName
    - Host::setAudioMixerLevels
    - Host::impl
    - Host::IHdmiInEvents::OnHdmiInEventHotPlug
    - Host::IHdmiInEvents::OnHdmiInEventSignalStatus
    - Host::IHdmiInEvents::OnHdmiInEventStatus
    - Host::IHdmiInEvents::OnHdmiInVideoModeUpdate
    - Host::IHdmiInEvents::OnHdmiInAllmStatus
    - Host::IHdmiInEvents::OnHdmiInAVIContentType
    - Host::IHdmiInEvents::OnHdmiInVRRStatus
    - Host::IHdmiInEvents::OnHdmiInAVLatency
    - Host::IVideoDeviceEvents::OnDisplayFrameratePreChange
    - Host::IVideoDeviceEvents::OnDisplayFrameratePostChange
    - Host::IVideoDeviceEvents::OnZoomSettingsChanged
    - Host::IVideoOutputPortEvents::OnResolutionPreChange
    - Host::IVideoOutputPortEvents::OnResolutionPostChange
    - Host::IVideoOutputPortEvents::OnHDCPStatusChange
    - Host::IVideoOutputPortEvents::OnVideoFormatUpdate
    - Host::IAudioOutputPortEvents::OnAssociatedAudioMixingChanged
    - Host::IAudioOutputPortEvents::OnAudioFaderControlChanged
    - Host::IAudioOutputPortEvents::OnAudioPrimaryLanguageChanged
    - Host::IAudioOutputPortEvents::OnAudioSecondaryLanguageChanged
    - Host::IAudioOutputPortEvents::OnAudioOutHotPlug
    - Host::IAudioOutputPortEvents::OnDolbyAtmosCapabilitiesChanged
    - Host::IAudioOutputPortEvents::OnAudioPortStateChanged
    - Host::IAudioOutputPortEvents::OnAudioModeEvent
    - Host::IAudioOutputPortEvents::OnAudioLevelChangedEvent
    - Host::IAudioOutputPortEvents::OnAudioFormatUpdate
    - Host::IDisplayDeviceEvents::OnDisplayHDMIHotPlug
    - Host::ICompositeInEvents::OnCompositeInHotPlug
    - Host::ICompositeInEvents::OnCompositeInSignalStatus
    - Host::ICompositeInEvents::OnCompositeInStatus
    - Host::ICompositeInEvents::OnCompositeInVideoModeUpdate
    - Host::IDisplayEvents::OnDisplayRxSense
    - Host::Register
    - Host::UnRegister
- ds/iarm/IarmImpl.cpp:
    - unregisterIarmEvents
    - registerIarmEvents
    - isValidOwner
    - RegisterIarmEvents
    - UnRegisterIarmEvents
    - iarmDisplayFrameratePreChangeHandler
    - iarmDisplayFrameratePostChangeHandler
    - iarmZoomSettingsChangedHandler
    - iarmResolutionPreChangeHandler
    - iarmResolutionPostChangeHandler
    - iarmHDCPStatusChangeHandler
    - iarmVideoFormatUpdateHandler
    - iarmAssociatedAudioMixingChangedHandler
    - iarmAudioFaderControlChangedHandler
    - iarmAudioPrimaryLanguageChangedHandler
    - iarmAudioSecondaryLanguageChangedHandler
    - iarmAudioOutHotPlugHandler
    - iarmDolbyAtmosCapabilitiesChangedHandler
    - iarmAudioPortStateChangedHandler
    - iarmAudioModeEventHandler
    - iarmAudioLevelChangedEventHandler
    - iarmAudioFormatUpdateHandler
    - iarmCompositeInHotPlugHandler
    - iarmCompositeInSignalStatusHandler
    - iarmCompositeInStatusHandler
    - iarmCompositeInVideoModeUpdateHandler
    - iarmDisplayDisplayRxSense
    - iarmDisplayHDMIHotPlugHandler
    - iarmHdmiInEventHotPlugHandler
    - iarmHdmiInEventSignalStatusHandler
    - iarmHdmiInEventStatusHandler
    - iarmHdmiInVideoModeUpdateHandler
    - iarmHdmiInAllmStatusHandler
    - iarmHdmiInVRRStatusHandler
    - iarmHdmiInAVIContentTypeHandler
    - iarmHdmiInAVLatencyHandler
    - IarmImpl::~IarmImpl
    - IarmImpl::Dispatch
    - IarmImpl::Register
    - IarmImpl::UnRegister
- ds/iarmProxy.cpp:
    - IARMProxy::IARMProxy
    - IARMProxy::~IARMProxy
    - IARMProxy::getInstance
    - IARMProxy::registerPowerEventHandler
    - IARMProxy::UnRegisterPowerEventHandler
- ds/init.cpp:
    - __attribute__
- ds/manager.cpp:
    - LoadDLSymbols
    - loadDeviceCapabilities
    - Manager::Manager
    - Manager::~Manager
    - initializeFunctionWithRetry
    - Manager::Initialize
    - Manager::load
    - Manager::DeInitialize
- ds/pixelResolution.cpp:
    - isValid
    - PixelResolution::getInstance
    - PixelResolution::PixelResolution
    - PixelResolution::~PixelResolution
- ds/sleepMode.cpp:
    - isValid
    - SleepMode::getInstance
    - SleepMode::getSleepModes
    - SleepMode::SleepMode
    - SleepMode::~SleepMode
- ds/stereoScopicMode.cpp:
    - isValid
    - StereoScopicMode::getInstance
    - StereoScopicMode::StereoScopicMode
    - StereoScopicMode::~StereoScopicMode
- ds/videoDFC.cpp:
    - isValid
    - VideoDFC::getInstance
    - VideoDFC::VideoDFC
    - VideoDFC::~VideoDFC
- ds/videoDevice.cpp:
    - isValid
    - VideoDevice::getInstance
    - VideoDevice::VideoDevice
    - VideoDevice::~VideoDevice
    - VideoDevice::setDFC
    - VideoDevice::setPlatformDFC
    - VideoDevice::getDFC
    - VideoDevice::getSupportedDFCs
    - VideoDevice::addDFC
    - VideoDevice::getHDRCapabilities
    - VideoDevice::getSettopSupportedResolutions
    - VideoDevice::getSupportedVideoCodingFormats
    - VideoDevice::getVideoCodecInfo
    - VideoDevice::forceDisableHDRSupport
    - VideoDevice::setFRFMode
    - VideoDevice::getFRFMode
    - VideoDevice::setDisplayframerate
    - VideoDevice::getCurrentDisframerate
- ds/videoDeviceConfig.cpp:
    - VideoDeviceConfig::VideoDeviceConfig
    - VideoDeviceConfig::~VideoDeviceConfig
    - VideoDeviceConfig::getInstance
    - VideoDeviceConfig::getDevices
    - VideoDeviceConfig::getDevice
    - VideoDeviceConfig::getDFCs
    - VideoDeviceConfig::getDFC
    - VideoDeviceConfig::getDefaultDFC
    - dumpconfig
    - VideoDeviceConfig::load
    - VideoDeviceConfig::release
- ds/videoOutputPort.cpp:
    - VideoOutputPort::getInstance
    - VideoOutputPort::VideoOutputPort
    - VideoOutputPort::setScartParameter
    - VideoOutputPort::getVideoEOTF
    - VideoOutputPort::getMatrixCoefficients
    - VideoOutputPort::getColorDepth
    - VideoOutputPort::getColorSpace
    - VideoOutputPort::getQuantizationRange
    - VideoOutputPort::getCurrentOutputSettings
    - VideoOutputPort::~VideoOutputPort
    - VideoOutputPort::getType
    - VideoOutputPort::getAudioOutputPort
    - VideoOutputPort::getResolution
    - VideoOutputPort::getDefaultResolution
    - VideoOutputPort::getDisplay
    - VideoOutputPort::isDisplayConnected
    - VideoOutputPort::isEnabled
    - VideoOutputPort::isActive
    - VideoOutputPort::isDynamicResolutionSupported
    - VideoOutputPort::setResolution
    - VideoOutputPort::setPreferredColorDepth
    - VideoOutputPort::getPreferredColorDepth
    - VideoOutputPort::getColorDepthCapabilities
    - VideoOutputPort::setDisplayConnected
    - VideoOutputPort::isContentProtected
    - VideoOutputPort::enable
    - VideoOutputPort::disable
    - VideoOutputPort::Display::Display
    - VideoOutputPort::Display::hasSurround
    - VideoOutputPort::Display::getSurroundMode
    - VideoOutputPort::Display::getEDIDBytes
    - VideoOutputPort::Display::~Display
    - VideoOutputPort::getHDCPStatus
    - VideoOutputPort::getHDCPProtocol
    - VideoOutputPort::getHDCPReceiverProtocol
    - VideoOutputPort::getHDCPCurrentProtocol
    - VideoOutputPort::getTVHDRCapabilities
    - VideoOutputPort::getSupportedTvResolutions
    - VideoOutputPort::forceDisable4KSupport
    - VideoOutputPort::setForceHDRMode
    - VideoOutputPort::IsOutputHDR
    - VideoOutputPort::ResetOutputToSDR
    - VideoOutputPort::SetHdmiPreference
    - VideoOutputPort::GetHdmiPreference
    - VideoOutputPort::Display::setAllmEnabled
    - VideoOutputPort::Display::setAVIContentType
    - VideoOutputPort::Display::setAVIScanInformation
- ds/videoOutputPortConfig.cpp:
    - VideoOutputPortConfig::VideoOutputPortConfig
    - VideoOutputPortConfig::~VideoOutputPortConfig
    - VideoOutputPortConfig::getInstance
    - VideoOutputPortConfig::getPixelResolution
    - VideoOutputPortConfig::getAspectRatio
    - VideoOutputPortConfig::getSSMode
    - VideoOutputPortConfig::getVideoResolution
    - VideoOutputPortConfig::getFrameRate
    - VideoOutputPortConfig::getPortType
    - VideoOutputPortConfig::getPort
    - VideoOutputPortConfig::getPorts
    - VideoOutputPortConfig::getSupportedTypes
    - VideoOutputPortConfig::getSupportedResolutions
    - dumpconfig
    - VideoOutputPortConfig::load
    - VideoOutputPortConfig::release
- ds/videoOutputPortType.cpp:
    - isValid
    - VideoOutputPortType::getInstance
    - VideoOutputPortType::VideoOutputPortType
    - VideoOutputPortType::~VideoOutputPortType
    - VideoOutputPortType::getPorts
    - VideoOutputPortType::enabledDTCP
    - VideoOutputPortType::enabledHDCP
    - VideoOutputPortType::setRestrictedResolution
    - VideoOutputPortType::addPort
    - VideoOutputPortType::isDTCPSupported
    - VideoOutputPortType::isHDCPSupported
    - VideoOutputPortType::isDynamicResolutionsSupported
    - VideoOutputPortType::getRestrictedResolution
    - VideoOutputPortType::getSupportedResolutions
- ds/videoResolution.cpp:
    - VideoResolution::getInstance
    - VideoResolution::VideoResolution
    - VideoResolution::~VideoResolution
    - VideoResolution::getPixelResolution
    - VideoResolution::getAspectRatio
    - VideoResolution::getStereoscopicMode
    - VideoResolution::getFrameRate
    - VideoResolution::isInterlaced
    - VideoResolution::isEnabled
- rpc/cli/dsAudio.c:
    - dsAudioPortInit
    - dsGetAudioPort
    - dsGetAudioEncoding
    - dsGetAudioFormat
    - dsGetStereoMode
    - dsGetStereoAuto
    - dsGetAudioGain
    - dsGetAudioDB
    - dsGetAudioLevel
    - dsGetAudioMaxDB
    - dsGetAudioMinDB
    - dsGetAudioOptimalLevel
    - dsIsAudioLoopThru
    - dsIsAudioMute
    - dsIsAudioPortEnabled
    - dsEnableAudioPort
    - dsGetEnablePersist
    - dsSetEnablePersist
    - dsSetAudioEncoding
    - dsSetStereoMode
    - dsSetStereoAuto
    - dsSetAudioGain
    - dsSetAudioDB
    - dsSetAudioLevel
    - dsSetAudioDucking
    - dsEnableLoopThru
    - dsSetAudioMute
    - dsAudioPortTerm
    - dsIsAudioMSDecode
    - dsIsAudioMS12Decode
    - dsEnableMS12Config
    - dsSetAudioDelay
    - dsSetDialogEnhancement
    - dsSetAudioCompression
    - dsSetDolbyVolumeMode
    - dsSetIntelligentEqualizerMode
    - dsGetAudioCompression
    - dsGetDialogEnhancement
    - dsGetDolbyVolumeMode
    - dsGetIntelligentEqualizerMode
    - dsGetVolumeLeveller
    - dsSetVolumeLeveller
    - dsGetBassEnhancer
    - dsSetBassEnhancer
    - dsIsSurroundDecoderEnabled
    - dsEnableSurroundDecoder
    - dsGetDRCMode
    - dsSetDRCMode
    - dsGetSurroundVirtualizer
    - dsSetSurroundVirtualizer
    - dsGetMISteering
    - dsSetMISteering
    - dsGetGraphicEqualizerMode
    - dsSetGraphicEqualizerMode
    - dsGetMS12AudioProfileList
    - dsGetMS12AudioProfile
    - dsSetMS12AudioProfile
    - dsSetAssociatedAudioMixing
    - dsGetAssociatedAudioMixing
    - dsSetFaderControl
    - dsGetFaderControl
    - dsSetPrimaryLanguage
    - dsGetPrimaryLanguage
    - dsSetSecondaryLanguage
    - dsGetSecondaryLanguage
    - dsSetMS12AudioProfileSetttingsOverride
    - dsGetSupportedARCTypes
    - dsAudioSetSAD
    - dsAudioEnableARC
    - dsGetAudioDelay
    - dsSetAudioAtmosOutputMode
    - dsGetSinkDeviceAtmosCapability
    - dsEnableLEConfig
    - dsGetLEConfig
    - dsGetAudioCapabilities
    - dsGetMS12Capabilities
    - dsAudioOutIsConnected
    - dsResetDialogEnhancement
    - dsResetBassEnhancer
    - dsResetSurroundVirtualizer
    - dsResetVolumeLeveller
    - dsGetHDMIARCPortId
    - dsSetAudioMixerLevels
- rpc/cli/dsCompositeIn.c:
    - dsCompositeInInit
    - dsCompositeInTerm
    - dsCompositeInGetNumberOfInputs
    - dsCompositeInGetStatus
    - dsCompositeInSelectPort
    - dsCompositeInScaleVideo
- rpc/cli/dsDisplay.c:
    - dsDisplayInit
    - dsGetDisplay
    - dsGetDisplayAspectRatio
    - dsGetEDID
    - dsGetEDIDBytes
    - dsSetAllmEnabled
    - dsSetAVIContentType
    - dsSetAVIScanInformation
    - dsDisplayTerm
- rpc/cli/dsFPD.c:
    - dsFPInit
    - dsFPTerm
    - dsSetFPText
    - dsSetFPTime
    - dsSetFPScroll
    - dsSetFPBlink
    - dsGetFPBrightness
    - dsGetFPDBrightness
    - dsSetFPBrightness
    - dsSetFPDBrightness
    - dsGetFPTextBrightness
    - dsSetFPTextBrightness
    - dsGetFPColor
    - dsSetFPColor
    - dsSetFPDColor
    - dsFPEnableCLockDisplay
    - dsSetFPState
    - dsGetFPTimeFormat
    - dsSetFPTimeFormat
    - dsGetFPState
    - dsSetFPDMode
- rpc/cli/dsHdmiIn.c:
    - dsHdmiInInit
    - dsHdmiInTerm
    - dsHdmiInGetNumberOfInputs
    - dsHdmiInGetStatus
    - dsHdmiInSelectPort
    - dsHdmiInScaleVideo
    - dsHdmiInSelectZoomMode
    - dsHdmiInGetCurrentVideoMode
    - dsGetEDIDBytesInfo
    - dsGetHDMISPDInfo
    - dsSetEdidVersion
    - dsGetEdidVersion
    - dsGetAllmStatus
    - dsGetSupportedGameFeaturesList
    - dsGetAVLatency
    - dsSetEdid2AllmSupport
    - dsGetEdid2AllmSupport
    - dsHdmiInSetVRRSupport
    - dsHdmiInGetVRRSupport
    - dsHdmiInGetVRRStatus
    - dsGetHdmiVersion
- rpc/cli/dsHost.cpp:
    - dsSetPreferredSleepMode
    - dsGetPreferredSleepMode
    - dsGetCPUTemperature
    - dsGetVersion
    - dsGetSocIDFromSDK
    - dsGetHostEDID
    - dsGetMS12ConfigType
- rpc/cli/dsVideoDevice.c:
    - dsVideoDeviceInit
    - dsGetVideoDevice
    - dsSetDFC
    - dsGetDFC
    - dsVideoDeviceTerm
    - dsGetHDRCapabilities
    - dsGetSupportedVideoCodingFormats
    - dsGetVideoCodecInfo
    - dsForceDisableHDRSupport
    - dsGetFRFMode
    - dsSetFRFMode
    - dsSetDisplayframerate
    - dsGetCurrentDisplayframerate
- rpc/cli/dsVideoPort.c:
    - dsVideoPortInit
    - dsGetVideoPort
    - dsIsHDCPEnabled
    - dsIsVideoPortEnabled
    - dsGetHDCPStatus
    - dsGetHDCPProtocol
    - dsGetHDCPReceiverProtocol
    - dsGetHDCPCurrentProtocol
    - dsIsDisplayConnected
    - dsIsDisplaySurround
    - dsGetSurroundMode
    - dsEnableVideoPort
    - dsGetResolution
    - dsVideoPortSetResolution
    - dsVideoPortGetPreferredColorDepth
    - dsVideoPortSetPreferredColorDepth
    - dsColorDepthCapabilities
    - dsVideoPortTerm
    - dsEnableHDCP
    - dsIsVideoPortActive
    - dsGetTVHDRCapabilities
    - dsSupportedTvResolutions
    - dsSetForceDisable4KSupport
    - dsGetForceDisable4KSupport
    - dsIsOutputHDR
    - dsResetOutputToSDR
    - dsSetHdmiPreference
    - dsGetHdmiPreference
    - dsGetVideoEOTF
    - dsGetMatrixCoefficients
    - dsGetColorDepth
    - dsGetColorSpace
    - dsGetQuantizationRange
    - dsGetCurrentOutputSettings
    - dsSetForceHDRMode
- rpc/cli/dsclientlogger.c:
    - DSClient_RegisterForLog
    - ds_client_log
- rpc/srv/dsAudio.c:
    - AudioConfigInit
    - dsAudioMgr_init
    - dsAudioMgr_term
    - _dsAudioPortInit
    - _dsGetAudioPort
    - _dsGetStereoMode
    - _dsSetStereoMode
    - _dsGetStereoAuto
    - _dsSetStereoAuto
    - _dsSetAudioDucking
    - _dsGetAudioGain
    - _dsGetAudioLevel
    - _dsSetAudioGain
    - _dsSetAudioLevel
    - setAudioDuckingAudioLevel
    - _dsSetAudioMute
    - _dsIsAudioMute
    - _dsIsAudioPortEnabled
    - dsSetAudioDelayInternal
    - _dsEnableAudioPort
    - _dsGetEnablePersist
    - _dsSetEnablePersist
    - _dsAudioPortTerm
    - _dsGetAudioFormat
    - _dsGetEncoding
    - _GetAudioPortType
    - _dsIsAudioMSDecode
    - _dsIsAudioMS12Decode
    - _dsSetAudioDelay
    - dsGetAudioDelayInternal
    - _dsGetAudioDelay
    - _dsGetAudioDelayOffset
    - _dsSetAudioAtmosOutputMode
    - _dsGetSinkDeviceAtmosCapability
    - _dsSetAudioCompression
    - _dsGetAudioCompression
    - _dsSetDialogEnhancement
    - _setDialogEnhancement
    - _dsGetDialogEnhancement
    - _dsSetDolbyVolumeMode
    - _dsGetDolbyVolumeMode
    - _dsSetIntelligentEqualizerMode
    - _dsGetIntelligentEqualizerMode
    - _dsGetVolumeLeveller
    - _dsSetVolumeLeveller
    - _setVolumeLeveller
    - _dsGetBassEnhancer
    - _dsSetBassEnhancer
    - _setBassEnhancer
    - _dsIsSurroundDecoderEnabled
    - _dsEnableSurroundDecoder
    - _dsGetDRCMode
    - _dsSetDRCMode
    - _dsGetSurroundVirtualizer
    - _dsSetSurroundVirtualizer
    - _setSurroundVirtualizer
    - _dsGetMISteering
    - _dsSetMISteering
    - _dsSetGraphicEqualizerMode
    - _dsGetGraphicEqualizerMode
    - _dsGetMS12AudioProfileList
    - _dsGetMS12AudioProfile
    - _dsSetMS12AudioProfile
    - _dsSetAssociatedAudioMixing
    - _dsGetAssociatedAudioMixing
    - _dsSetFaderControl
    - _dsGetFaderControl
    - _dsSetPrimaryLanguage
    - _dsGetPrimaryLanguage
    - _dsSetSecondaryLanguage
    - _dsGetSecondaryLanguage
    - _dsSetMS12SetttingsOverride
    - _dsGetSupportedARCTypes
    - _dsAudioSetSAD
    - _dsAudioEnableARC
    - _dsEnableLEConfig
    - _dsGetLEConfig
    - _GetAudioModeFromPersistent
    - _dsGetAudioCapabilities
    - _dsGetMS12Capabilities
    - _dsAudioOutPortConnectCB
    - _dsAudioOutRegisterConnectCB
    - _dsAudioOutIsConnected
    - _dsAudioFormatUpdateCB
    - _dsAudioFormatUpdateRegisterCB
    - _dsAudioAtmosCapsChangeCB
    - _dsAudioAtmosCapsChangeRegisterCB
    - _dsResetBassEnhancer
    - _resetBassEnhancer
    - _dsResetVolumeLeveller
    - _resetVolumeLeveller
    - _dsResetSurroundVirtualizer
    - _resetSurroundVirtualizer
    - _dsResetDialogEnhancement
    - _resetDialogEnhancerLevel
    - _dsGetCurrentProfileProperty
    - _dsGenerateProfileProperty
    - _dsMS12ProfileSettingOverride
    - _dsMs12ProfileSupported
    - _dsGetHDMIARCPortId
    - persist_audioLevel_timer_threadFunc
    - setAudioMixerLevels
    - _dsSetAudioMixerLevels
- rpc/srv/dsAudioConfig.c:
    - audioDumpconfig
    - allocateAndCopyAudioConfigs
    - allocateAndCopyAudioPorts
    - dsLoadAudioOutputPortConfig
    - _dsGetAudioTypeConfigs
    - _dsGetAudioPortConfigs
    - dsAudioConfigFree
- rpc/srv/dsCompositeIn.c:
    - dsCompositeInMgr_init
    - dsCompositeInMgr_term
    - _dsCompositeInInit
    - _dsCompositeInTerm
    - _dsCompositeInGetNumberOfInputs
    - _dsCompositeInGetStatus
    - _dsCompositeInSelectPort
    - _dsCompositeInScaleVideo
    - _dsCompositeInConnectCB
    - _dsCompositeInSignalChangeCB
    - _dsCompositeInStatusChangeCB
    - _dsCompositeInVideoModeUpdateCB
- rpc/srv/dsConfigs.c:
    - LoadDLSymbols
    - loadDeviceCapabilities
    - dsLoadConfigs
    - dsFreeConfig
- rpc/srv/dsDisplay.c:
    - dsDisplayMgr_init
    - dsDisplayMgr_term
    - _dsDisplayInit
    - _dsGetDisplay
    - _dsGetDisplayAspectRatio
    - _dsGetEDID
    - _dsGetEDIDBytes
    - _dsSetAllmEnabled
    - _dsSetAVIContentType
    - _dsSetAVIScanInformation
    - _dsDisplayTerm
    - _dsDisplayEventCallback
    - filterEDIDResolution
    - dumpEDIDInformation
    - _GetDisplayPortType
- rpc/srv/dsFPD.c:
    - numberToString
    - stringToNumber
    - enumToColor
    - dsFPDMgr_init
    - dsFPDMgr_term
    - _dsFPInit
    - _dsFPTerm
    - _dsSetFPText
    - _dsSetFPTime
    - _dsSetFPScroll
    - _dsSetFPBlink
    - _dsGetFPBrightness
    - _dsSetFPBrightness
    - _dsGetFPTextBrightness
    - _dsSetFPTextBrightness
    - _dsGetFPColor
    - _dsSetFPColor
    - _dsFPEnableCLockDisplay
    - _dsSetFPState
    - _dsGetTimeFormat
    - _dsSetTimeFormat
    - _dsGetFPState
    - _dsSetFPDMode
- rpc/srv/dsHdmiIn.c:
    - getDynamicAutoLatencyConfig
    - isHdmiARCPort
    - getEDIDBytesInfo
    - getHDMISPDInfo
    - setEdidVersion
    - getEdidVersion
    - getAllmStatus
    - getSupportedGameFeaturesList
    - getAVLatency_hal
    - getHdmiVersion
    - dsHdmiInMgr_init
    - dsHdmiInMgr_term
    - _dsHdmiInInit
    - _dsHdmiInTerm
    - _dsHdmiInGetNumberOfInputs
    - _dsHdmiInGetStatus
    - _dsHdmiInSelectPort
    - _dsHdmiInScaleVideo
    - _dsHdmiInSelectZoomMode
    - _dsHdmiInGetCurrentVideoMode
    - _dsHdmiInConnectCB
    - _dsHdmiInSignalChangeCB
    - _dsHdmiInStatusChangeCB
    - _dsHdmiInVideoModeUpdateCB
    - _dsHdmiInAllmChangeCB
    - _dsHdmiInVRRChangeCB
    - _dsHdmiInAviContentTypeChangeCB
    - _dsHdmiInAVLatencyChangeCB
    - _dsGetEDIDBytesInfo
    - _dsGetHDMISPDInfo
    - _dsSetEdidVersion
    - _dsGetEdidVersion
    - _dsGetAllmStatus
    - _dsGetSupportedGameFeaturesList
    - _dsGetAVLatency
    - updateEdidAllmBitValuesInPersistence
    - setEdid2AllmSupport
    - _dsSetEdid2AllmSupport
    - _dsGetEdid2AllmSupport
    - updateVRRBitValuesInPersistence
    - setVRRSupport
    - _dsSetVRRSupport
    - getVRRSupport
    - _dsGetVRRSupport
    - getVRRStatus
    - _dsGetVRRStatus
    - _dsGetHdmiVersion
- rpc/srv/dsHost.cpp:
    - dsHostMgr_init
    - dsHostMgr_term
    - _dsSetPreferredSleepMode
    - _dsGetPreferredSleepMode
    - enumToString
    - stringToEnum
    - _dsGetCPUTemperature
    - _dsGetVersion
    - _dsGetMS12ConfigType
    - _dsGetSocIDFromSDK
    - _dsGetHostEDID
- rpc/srv/dsMgr.c:
    - searchRdkProfile
    - dsMgr_init
    - dsMgr_term
- rpc/srv/dsVideoDevice.c:
    - dsVideoDeviceMgr_init
    - dsVideoDeviceMgr_term
    - _dsVideoDeviceInit
    - _dsGetVideoDevice
    - _dsSetDFC
    - _dsGetDFC
    - _dsVideoDeviceTerm
    - _dsGetHDRCapabilities
    - _dsGetSupportedVideoCodingFormats
    - _dsGetVideoCodecInfo
    - _dsForceDisableHDR
    - _dsSetFRFMode
    - _dsGetFRFMode
    - _dsGetCurrentDisframerate
    - _dsSetDisplayframerate
    - _dsSendDisplayFrameRateStatusChangeEventCallBack
    - _dsFramerateStatusPreChangeCB
    - _dsFramerateStatusPostChangeCB
- rpc/srv/dsVideoDeviceConfig.c:
    - videoDeviceDumpconfig
    - allocateAndCopyVideoDeviceConfigs
    - dsLoadVideoDeviceConfig
    - _dsGetVideoDeviceConfigs
    - dsVideoDeviceConfigFree
- rpc/srv/dsVideoPort.c:
    - VideoConfigInit
    - dsVideoPortMgr_init
    - dsVideoPortMgr_term
    - _dsVideoPortInit
    - _dsGetVideoPort
    - _dsIsVideoPortEnabled
    - _dsIsVideoPortActive
    - _dsGetVideoEOTF
    - _dsGetMatrixCoefficients
    - _dsGetColorDepth
    - _dsGetColorSpace
    - _dsGetQuantizationRange
    - _dsGetCurrentOutputSettings
    - _dsIsHDCPEnabled
    - _dsIsDisplayConnected
    - _dsIsDisplaySurround
    - _dsGetSurroundMode
    - _dsEnableVideoPort
    - _dsGetResolution
    - _dsSetResolution
    - getPersistentColorDepth
    - handleDsGetPreferredColorDepth
    - _dsGetPreferredColorDepth
    - getBestSupportedColorDepth
    - handleDsSetPreferredColorDepth
    - setPreferredColorDepth
    - _dsSetPreferredColorDepth
    - handleDsColorDepthCapabilities
    - _dsColorDepthCapabilities
    - resetColorDepthOnHdmiReset
    - _dsVideoPortTerm
    - _dsEnableHDCP
    - _dsSendVideoPortPostResolutionCall
    - _dsVideoPortPreResolutionCall
    - _dsHdcpCallback
    - _dsGetHDCPStatus
    - _dsGetHDCPProtocol
    - _dsGetHDCPReceiverProtocol
    - dsGetHDCPCurrentProtocolInternal
    - _dsGetHDCPCurrentProtocol
    - _dsGetTVHDRCapabilities
    - _dsSupportedTvResolutions
    - _GetVideoPortType
    - persistResolution
    - _dsInitResolution
    - getCompatibleResolution
    - IsCompatibleResolution
    - getPixelResolution
    - _dsSetForceDisable4K
    - _dsSetForceHDRMode
    - _dsGetForceDisable4K
    - _dsIsOutputHDR
    - _dsResetOutputToSDR
    - _dsSetHdmiPreference
    - _dsGetHdmiPreference
    - _dsSetBackgroundColor
    - _dsVideoFormatUpdateCB
    - _dsVideoFormatUpdateRegisterCB
    - isComponentPortPresent
    - _dsGetIgnoreEDIDStatus
    - getHdmiConnectionName
    - getHdcpStatusName
    - getHdcpVersionName
    - _dsSyncHdmiStatus
    - dsGetDefaultPortHandle
- rpc/srv/dsVideoPortConfig.c:
    - videoPortDumpconfig
    - allocateAndCopyVideoPortConfigs
    - allocateAndCopyVideoPortPorts
    - allocateAndCopyVideoPortResolutions
    - dsLoadVideoOutputPortConfig
    - _dsGetVideoPortTypeConfigs
    - _dsGetVideoPortPortConfigs
    - _dsGetVideoPortResolutions
    - _dsGetDefaultResolutionIndex
    - dsVideoPortConfigFree
- rpc/srv/dsserverlogger.c:
    - DSServer_RegisterForLog
    - dsServer_Rdklogger_Init
    - ds_server_log
- rpc/srv/hostPersistence.cpp:
    - HostPersistence::HostPersistence
    - HostPersistence::~HostPersistence
    - HostPersistence::getInstance
    - HostPersistence::load
    - HostPersistence::getProperty
    - HostPersistence::getDefaultProperty
    - HostPersistence::persistHostProperty
    - HostPersistence::loadFromFile
    - HostPersistence::writeToFile
- ds/include/manager.hpp:
    - Manager
- ds/include/host.hpp:
    - Host
    - IHdmiInEvents
    - ICompositeInEvents
    - IDisplayEvents
    - IVideoDeviceEvents
    - IVideoOutputPortEvents
    - IAudioOutputPortEvents
    - IDisplayDeviceEvents
- ds/include/audioOutputPort.hpp:
    - AudioOutputPort
- ds/audioOutputPortConfig.hpp:
    - AudioOutputPortConfig
- ds/include/videoOutputPort.hpp:
    - VideoOutputPort
- ds/videoOutputPortConfig.hpp:
    - VideoOutputPortConfig
- ds/videoDeviceConfig.hpp:
    - VideoDeviceConfig
- ds/include/exception.hpp, ds/include/illegalArgumentException.hpp, ds/include/unsupportedOperationException.hpp:
    - Exception, IllegalArgumentException, UnsupportedOperationException
- rpc/srv/dsPluginOwnership.h:
    - dsMgrPluginEnabled
- rpc/include/dsRpc.h, rpc/include/dsMgr.h:
    - IARM_BUS_DSMGR_NAME
    - IARM_BUS_DSMGR_API_* call names
    - IARM_BUS_DSMGR_EVENT_* event ids
- test/testHost.cpp, test/testVideoDevice.cpp, test/testVideoDisplay.cpp, test/testFrontPannel.cpp, test/testConfigAOP.cpp, test/testConfigVOP.cpp, test/testGetAudioConfig.cpp, test/testSetAudioConfig.cpp, test/testGetVideoOutputPorts.cpp, test/testAopRpc.cpp, test/testPersistence.cpp, test/testLogger.cpp:
    - test programs exercising the above
- ds/include/sleepMode.hpp:
    - SleepMode
- ds/iarmProxy.hpp:
    - IARMProxy
- ds/include/dslogger.h:
    - ds_log
    - DS_RegisterForLog
- rpc/include/dsserverlogger.h:
    - ds_server_log
    - DSServer_RegisterForLog
- rpc/include/dsclientlogger.h:
    - ds_client_log
    - DSClient_RegisterForLog
- rpc/include/hostPersistence.hpp:
    - HostPersistence
- rpc/include/dsAudioConfig.h, rpc/include/dsVideoPortConfig.h, rpc/include/dsVideoDeviceConfig.h, rpc/include/dsConfigs.h:
    - configuration loader declarations

---

## Open Queries

- The Requirements section keeps the OpenSpec `### Requirement:` / `#### Scenario:` format rather than the template's bullet list, so `openspec validate` continues to work. Confirm this is acceptable.
- Ten requirements exceed 500 characters and trigger validation warnings. Should they be split?
- Security: should access control for IARM calls and permissions of the `hostData` file be specified? Should `ds_client_log` be fixed to use `printf("%s", ...)`?
- Performance: are there latency or startup-time goals beyond the retry budgets?
- Versioning: which HAL versions are supported, and is there a compatibility policy for IARM payload structures?
- Conformance: which of the test and sample programs are required to pass, and where are results kept?
- The HDMI input and composite input requirement lists more operations than are defined in `ds/hdmiIn.cpp` and `ds/compositeIn.cpp`; confirm the list against the headers. The RPC server and client implement the full set.
- `test/testLogger.cpp` tests `rdkutil::Logger`, which is not part of this component, and `test/testVideoDisplay.cpp` runs a test case named `test_AudioOutputPortConfig_load`; confirm what they are meant to cover.
- `dsMgr_init()` is declared in `rpc/include/dsMgr.h` but its caller is outside this repository.
- `IARMProxy::registerPowerEventHandler` and `UnRegisterPowerEventHandler` are empty and `ds/init.cpp` hooks are compiled out. Remove them or implement them?
- Resolved: the HAL library name is the build-time macro `RDK_DSHAL_NAME` (README `libds-hal.so.0`, default `libdshal.so`, CI `libdshal.so`).
- Resolved: the README says persistence is not implemented, but `HostPersistence` persists settings in the RPC server.

## References

- README.md
- CHANGELOG.md
- rpc/srv/dsPluginOwnership.h
- rpc/include/dsMgr.h
- rpc/include/dsRpc.h
- cov_build.sh
- .github/workflows/native_full_build.yml

## Change History

- [2026-12-28] - openspec-templater - Restructured to match spec template.
- [2026-12-28] - openspec-coverage follow-up - Added full Covered Code mapping, requirements for logging, sleep modes, config loaders, audio level persistence, IARM proxy and security; added architecture, interface, performance, security, versioning and conformance content; corrected threading requirement.
