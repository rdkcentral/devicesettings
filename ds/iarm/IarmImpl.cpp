#include <chrono>
#include <cstring>
#include <mutex>
#include <sstream>

#include "IarmImpl.hpp"

#include "dsMgr.h"
#include "dslogger.h"

#include "libIBus.h"

namespace device {

struct EventHandlerMapping {
    IARM_EventId_t eventId;
    IARM_EventHandler_t handler;
};

// unregisterIarmEvents can be called by registerIarmEvents in case of failure.
// Hence defined before registerIarmEvents
template <size_t N>
static bool unregisterIarmEvents(const EventHandlerMapping (&handlers)[N])
{
    bool unregistered = true;

    for (const auto& eh : handlers) {
        if (IARM_RESULT_SUCCESS != IARM_Bus_UnRegisterEventHandler(IARM_BUS_DSMGR_NAME, eh.eventId)) {
            INT_ERROR("Failed to unregister IARM event handler for %d", eh.eventId);
            unregistered = false;
            // don't break here, try to unregister all handlers
        }
    }
    return unregistered;
}

template <size_t N>
static bool registerIarmEvents(const EventHandlerMapping (&handlers)[N])
{
    bool registered = true;

    for (const auto& eh : handlers) {
        if (IARM_RESULT_SUCCESS != IARM_Bus_RegisterEventHandler(IARM_BUS_DSMGR_NAME, eh.eventId, eh.handler)) {
            INT_ERROR("Failed to register IARM event handler for %d", eh.eventId);
            registered = false;
            // no point in continuing as we will attempt to unregister anyway
            break;
        }
    }

    if (!registered) {
        // in case of failure / partial failure
        // we should unregister any handlers that were registered
        unregisterIarmEvents(handlers);
    }

    return registered;
}

inline bool isValidOwner(const char* owner)
{
    if (std::string(IARM_BUS_DSMGR_NAME) != std::string(owner)) {
        INT_ERROR("Invalid owner %s, expected %s", owner, IARM_BUS_DSMGR_NAME);
        return false;
    }
    return true;
}

// IARMGroupXYZ are c to c++ shim (all methods are static)
// Required to perform group event register and unregister with IARM
// Thread safety to be ensured by the caller
class IARMGroupVideoDevice {
public:
    static bool RegisterIarmEvents()
    {
        return registerIarmEvents(handlers);
    }

    static bool UnRegisterIarmEvents()
    {
        return unregisterIarmEvents(handlers);
    }

private:
    static void iarmDisplayFrameratePreChangeHandler(const char* owner, IARM_EventId_t eventId, void* data, size_t)
    {
        INT_INFO("IARM_BUS_DSMGR_EVENT_DISPLAY_FRAMRATE_PRECHANGE received owner = %s, eventId = %d", owner, eventId);

        if (!isValidOwner(owner)) {
            return;
        }

        auto* eventData = static_cast<IARM_Bus_DSMgr_EventData_t*>(data);

        if (eventData) {
            std::string framerate(eventData->data.DisplayFrameRateChange.framerate);

            IarmImpl::Dispatch([&framerate](IVideoDeviceEvents* listener) {
                listener->OnDisplayFrameratePreChange(framerate);
            });
        } else {
            INT_ERROR("Invalid data received for display framerate pre-change");
        }
    }

    static void iarmDisplayFrameratePostChangeHandler(const char* owner, IARM_EventId_t eventId, void* data, size_t)
    {
        INT_INFO("IARM_BUS_DSMGR_EVENT_DISPLAY_FRAMRATE_POSTCHANGE received owner = %s, eventId = %d", owner, eventId);

        if (!isValidOwner(owner)) {
            return;
        }

        auto* eventData = static_cast<IARM_Bus_DSMgr_EventData_t*>(data);

        if (eventData) {
            std::string framerate(eventData->data.DisplayFrameRateChange.framerate);

            IarmImpl::Dispatch([&framerate](IVideoDeviceEvents* listener) {
                listener->OnDisplayFrameratePostChange(framerate);
            });
        } else {
            INT_ERROR("Invalid data received for display framerate post-change");
        }
    }

    static void iarmZoomSettingsChangedHandler(const char* owner, IARM_EventId_t eventId, void* data, size_t)
    {
        INT_INFO("IARM_BUS_DSMGR_EVENT_ZOOM_SETTINGS received owner = %s, eventId = %d", owner, eventId);

        if (!isValidOwner(owner)) {
            return;
        }

        auto* eventData = static_cast<IARM_Bus_DSMgr_EventData_t*>(data);

        if (eventData) {
            dsVideoZoom_t zoomSetting = static_cast<dsVideoZoom_t>(eventData->data.dfc.zoomsettings);

            IarmImpl::Dispatch([zoomSetting](IVideoDeviceEvents* listener) {
                listener->OnZoomSettingsChanged(zoomSetting);
            });
        } else {
            INT_ERROR("Invalid data received for zoom settings change");
        }
    };

    static constexpr EventHandlerMapping handlers[] = {
        { IARM_BUS_DSMGR_EVENT_DISPLAY_FRAMRATE_PRECHANGE,  &IARMGroupVideoDevice::iarmDisplayFrameratePreChangeHandler  },
        { IARM_BUS_DSMGR_EVENT_DISPLAY_FRAMRATE_POSTCHANGE, &IARMGroupVideoDevice::iarmDisplayFrameratePostChangeHandler },
        { IARM_BUS_DSMGR_EVENT_ZOOM_SETTINGS,               &IARMGroupVideoDevice::iarmZoomSettingsChangedHandler        },
    };
};

class IARMGroupVideoOutputPort {
public:
    static bool RegisterIarmEvents()
    {
        return registerIarmEvents(handlers);
    }

    static bool UnRegisterIarmEvents()
    {
        return unregisterIarmEvents(handlers);
    }

private:
    static void iarmResolutionPreChangeHandler(const char* owner, IARM_EventId_t eventId, void* data, size_t)
    {
        INT_INFO("IARM_BUS_DSMGR_EVENT_RES_PRECHANGE received owner = %s, eventId = %d", owner, eventId);

        if (!isValidOwner(owner)) {
            return;
        }

        auto* eventData = static_cast<IARM_Bus_DSMgr_EventData_t*>(data);

        if (eventData) {
            int width  = eventData->data.resn.width;
            int height = eventData->data.resn.height;

            IarmImpl::Dispatch([width, height](IVideoOutputPortEvents* listener) {
                listener->OnResolutionPreChange(width, height);
            });
        } else {
            INT_ERROR("Invalid data received for resolution pre-change");
        }
    }

    static void iarmResolutionPostChangeHandler(const char* owner, IARM_EventId_t eventId, void* data, size_t)
    {
        INT_INFO("IARM_BUS_DSMGR_EVENT_RES_POSTCHANGE received owner = %s, eventId = %d", owner, eventId);

        if (!isValidOwner(owner)) {
            return;
        }

        auto* eventData = static_cast<IARM_Bus_DSMgr_EventData_t*>(data);

        if (eventData) {
            int width  = eventData->data.resn.width;
            int height = eventData->data.resn.height;

            IarmImpl::Dispatch([width, height](IVideoOutputPortEvents* listener) {
                listener->OnResolutionPostChange(width, height);
            });
        } else {
            INT_ERROR("Invalid data received for resolution post-change");
        }
    }

    static void iarmHDCPStatusChangeHandler(const char* owner, IARM_EventId_t eventId, void* data, size_t)
    {
        INT_INFO("IARM_BUS_DSMGR_EVENT_HDCP_STATUS received owner = %s, eventId = %d", owner, eventId);

        if (!isValidOwner(owner)) {
            return;
        }

        auto* eventData = static_cast<IARM_Bus_DSMgr_EventData_t*>(data);

        if (eventData) {
            dsHdcpStatus_t hdcpStatus = static_cast<dsHdcpStatus_t>(eventData->data.hdmi_hdcp.hdcpStatus);
            IarmImpl::Dispatch([hdcpStatus](IVideoOutputPortEvents* listener) {
                listener->OnHDCPStatusChange(hdcpStatus);
            });
        } else {
            INT_ERROR("Invalid data received for HDCP status change");
        }
    }

    static void iarmVideoFormatUpdateHandler(const char* owner, IARM_EventId_t eventId, void* data, size_t)
    {
        INT_INFO("IARM_BUS_DSMGR_EVENT_VIDEO_FORMAT_UPDATE received owner = %s, eventId = %d", owner, eventId);

        if (!isValidOwner(owner)) {
            return;
        }

        auto* eventData = static_cast<IARM_Bus_DSMgr_EventData_t*>(data);

        if (eventData) {
            dsHDRStandard_t videoFormat = eventData->data.VideoFormatInfo.videoFormat;

            IarmImpl::Dispatch([videoFormat](IVideoOutputPortEvents* listener) {
                listener->OnVideoFormatUpdate(videoFormat);
            });
        } else {
            INT_ERROR("Invalid data received for video format update");
        }
    }

    static constexpr EventHandlerMapping handlers[] = {
        { IARM_BUS_DSMGR_EVENT_RES_PRECHANGE,       &IARMGroupVideoOutputPort::iarmResolutionPreChangeHandler  },
        { IARM_BUS_DSMGR_EVENT_RES_POSTCHANGE,      &IARMGroupVideoOutputPort::iarmResolutionPostChangeHandler },
        { IARM_BUS_DSMGR_EVENT_HDCP_STATUS,         &IARMGroupVideoOutputPort::iarmHDCPStatusChangeHandler     },
        { IARM_BUS_DSMGR_EVENT_VIDEO_FORMAT_UPDATE, &IARMGroupVideoOutputPort::iarmVideoFormatUpdateHandler    },
    };
};

class IARMGroupAudioOutputPort {
public:
    static bool RegisterIarmEvents()
    {
        return registerIarmEvents(handlers);
    }

    static bool UnRegisterIarmEvents()
    {
        return unregisterIarmEvents(handlers);
    }

private:
    static void iarmAssociatedAudioMixingChangedHandler(const char* owner, IARM_EventId_t eventId, void* data, size_t)
    {
        INT_INFO("IARM_BUS_DSMGR_EVENT_AUDIO_ASSOCIATED_AUDIO_MIXING_CHANGED received owner = %s, eventId = %d", owner, eventId);

        if (!isValidOwner(owner)) {
            return;
        }

        auto* eventData = static_cast<IARM_Bus_DSMgr_EventData_t*>(data);

        if (eventData) {
            bool mixing = eventData->data.AssociatedAudioMixingInfo.mixing;

            IarmImpl::Dispatch([mixing](IAudioOutputPortEvents* listener) {
                listener->OnAssociatedAudioMixingChanged(mixing);
            });
        } else {
            INT_ERROR("Invalid data received for associated audio mixing change");
        }
    };

    static void iarmAudioFaderControlChangedHandler(const char* owner, IARM_EventId_t eventId, void* data, size_t)
    {
        INT_INFO("IARM_BUS_DSMGR_EVENT_AUDIO_FADER_CONTROL_CHANGED received owner = %s, eventId = %d", owner, eventId);

        if (!isValidOwner(owner)) {
            return;
        }

        auto* eventData = static_cast<IARM_Bus_DSMgr_EventData_t*>(data);

        if (eventData) {
            int mixerBalance = eventData->data.FaderControlInfo.mixerbalance;

            IarmImpl::Dispatch([mixerBalance](IAudioOutputPortEvents* listener) {
                listener->OnAudioFaderControlChanged(mixerBalance);
            });
        } else {
            INT_ERROR("Invalid data received for audio fader control change");
        }
    };

    static void iarmAudioPrimaryLanguageChangedHandler(const char* owner, IARM_EventId_t eventId, void* data, size_t)
    {
        INT_INFO("IARM_BUS_DSMGR_EVENT_AUDIO_PRIMARY_LANGUAGE_CHANGED received owner = %s, eventId = %d", owner, eventId);

        if (!isValidOwner(owner)) {
            return;
        }

        auto* eventData = static_cast<IARM_Bus_DSMgr_EventData_t*>(data);

        if (eventData) {
            std::string primaryLanguage(eventData->data.AudioLanguageInfo.audioLanguage);

            IarmImpl::Dispatch([&primaryLanguage](IAudioOutputPortEvents* listener) {
                listener->OnAudioPrimaryLanguageChanged(primaryLanguage);
            });
        } else {
            INT_ERROR("Invalid data received for primary language change");
        }
    };

    static void iarmAudioSecondaryLanguageChangedHandler(const char* owner, IARM_EventId_t eventId, void* data, size_t)
    {
        INT_INFO("IARM_BUS_DSMGR_EVENT_AUDIO_SECONDARY_LANGUAGE_CHANGED received owner = %s, eventId = %d", owner, eventId);

        if (!isValidOwner(owner)) {
            return;
        }

        auto* eventData = static_cast<IARM_Bus_DSMgr_EventData_t*>(data);

        if (eventData) {
            std::string secondaryLanguage(eventData->data.AudioLanguageInfo.audioLanguage);

            IarmImpl::Dispatch([&secondaryLanguage](IAudioOutputPortEvents* listener) {
                listener->OnAudioSecondaryLanguageChanged(secondaryLanguage);
            });
        } else {
            INT_ERROR("Invalid data received for secondary language change");
        }
    };

    static void iarmAudioOutHotPlugHandler(const char* owner, IARM_EventId_t eventId, void* data, size_t)
    {
        INT_INFO("IARM_BUS_DSMGR_EVENT_AUDIO_OUT_HOTPLUG received owner = %s, eventId = %d", owner, eventId);

        if (!isValidOwner(owner)) {
            return;
        }

        auto* eventData = static_cast<IARM_Bus_DSMgr_EventData_t*>(data);

        if (eventData) {
            dsAudioPortType_t portType = eventData->data.audio_out_connect.portType;
            uint32_t uiPortNumber      = eventData->data.audio_out_connect.uiPortNo;
            bool isPortConnected       = eventData->data.audio_out_connect.isPortConnected;

            IarmImpl::Dispatch([portType, uiPortNumber, isPortConnected](IAudioOutputPortEvents* listener) {
                listener->OnAudioOutHotPlug(portType, uiPortNumber, isPortConnected);
            });
        } else {
            INT_ERROR("Invalid data received for audio out hot plug change");
        }
    };

    static void iarmDolbyAtmosCapabilitiesChangedHandler(const char* owner, IARM_EventId_t eventId, void* data, size_t)
    {
        INT_INFO("IARM_BUS_DSMGR_EVENT_ATMOS_CAPS_CHANGED received owner = %s, eventId = %d", owner, eventId);

        if (!isValidOwner(owner)) {
            return;
        }

        auto* eventData = static_cast<IARM_Bus_DSMgr_EventData_t*>(data);

        if (eventData) {
            dsATMOSCapability_t atmosCapability = eventData->data.AtmosCapsChange.caps;
            bool status                         = eventData->data.AtmosCapsChange.status;

            IarmImpl::Dispatch([atmosCapability, status](IAudioOutputPortEvents* listener) {
                listener->OnDolbyAtmosCapabilitiesChanged(atmosCapability, status);
            });

        } else {
            INT_ERROR("Invalid data received for Dolby Atmos capabilities change");
        }
    };

    static void iarmAudioPortStateChangedHandler(const char* owner, IARM_EventId_t eventId, void* data, size_t)
    {
        INT_INFO("IARM_BUS_DSMGR_EVENT_AUDIO_PORT_STATE received owner = %s, eventId = %d", owner, eventId);

        if (!isValidOwner(owner)) {
            return;
        }

        auto* eventData = static_cast<IARM_Bus_DSMgr_EventData_t*>(data);

        if (eventData) {
            dsAudioPortState_t audioPortState = eventData->data.AudioPortStateInfo.audioPortState;

            IarmImpl::Dispatch([audioPortState](IAudioOutputPortEvents* listener) {
                listener->OnAudioPortStateChanged(audioPortState);
            });
        } else {
            INT_ERROR("Invalid data received for audio port state change");
        }
    };

    static void iarmAudioModeEventHandler(const char* owner, IARM_EventId_t eventId, void* data, size_t)
    {
        INT_INFO("IARM_BUS_DSMGR_EVENT_AUDIO_MODE received owner = %s, eventId = %d", owner, eventId);

        if (!isValidOwner(owner)) {
            return;
        }

        auto* eventData = static_cast<IARM_Bus_DSMgr_EventData_t*>(data);

        if (eventData) {
            dsAudioPortType_t audioPortType     = static_cast<dsAudioPortType_t>(eventData->data.Audioport.type);
            dsAudioStereoMode_t audioStereoMode = static_cast<dsAudioStereoMode_t>(eventData->data.Audioport.mode);

            IarmImpl::Dispatch([audioPortType, audioStereoMode](IAudioOutputPortEvents* listener) {
                listener->OnAudioModeEvent(audioPortType, audioStereoMode);
            });
        } else {
            INT_ERROR("Invalid data received for audio mode change");
        }
    };

    static void iarmAudioLevelChangedEventHandler(const char* owner, IARM_EventId_t eventId, void* data, size_t)
    {
        INT_INFO("IARM_BUS_DSMGR_EVENT_AUDIO_LEVEL_CHANGED received owner = %s, eventId = %d", owner, eventId);

        if (!isValidOwner(owner)) {
            return;
        }

        auto* eventData = static_cast<IARM_Bus_DSMgr_EventData_t*>(data);

        if (eventData) {
            int audioLevel = eventData->data.AudioLevelInfo.level;

            IarmImpl::Dispatch([audioLevel](IAudioOutputPortEvents* listener) {
                listener->OnAudioLevelChangedEvent(audioLevel);
            });
        } else {
            INT_ERROR("Invalid data received for audio level change");
        }
    };

    static void iarmAudioFormatUpdateHandler(const char* owner, IARM_EventId_t eventId, void* data, size_t)
    {
        INT_INFO("IARM_BUS_DSMGR_EVENT_AUDIO_FORMAT_UPDATE received owner = %s, eventId = %d", owner, eventId);

        if (!isValidOwner(owner)) {
            return;
        }

        auto* eventData = static_cast<IARM_Bus_DSMgr_EventData_t*>(data);

        if (eventData) {
            dsAudioFormat_t audioFormat = eventData->data.AudioFormatInfo.audioFormat;

            IarmImpl::Dispatch([audioFormat](IAudioOutputPortEvents* listener) {
                listener->OnAudioFormatUpdate(audioFormat);
            });
        } else {
            INT_ERROR("Invalid data received for audio format update");
        }
    };

private:
    static constexpr EventHandlerMapping handlers[] = {
        { IARM_BUS_DSMGR_EVENT_AUDIO_ASSOCIATED_AUDIO_MIXING_CHANGED, &IARMGroupAudioOutputPort::iarmAssociatedAudioMixingChangedHandler  },
        { IARM_BUS_DSMGR_EVENT_AUDIO_FADER_CONTROL_CHANGED,           &IARMGroupAudioOutputPort::iarmAudioFaderControlChangedHandler      },
        { IARM_BUS_DSMGR_EVENT_AUDIO_PRIMARY_LANGUAGE_CHANGED,        &IARMGroupAudioOutputPort::iarmAudioPrimaryLanguageChangedHandler   },
        { IARM_BUS_DSMGR_EVENT_AUDIO_SECONDARY_LANGUAGE_CHANGED,      &IARMGroupAudioOutputPort::iarmAudioSecondaryLanguageChangedHandler },
        { IARM_BUS_DSMGR_EVENT_AUDIO_OUT_HOTPLUG,                     &IARMGroupAudioOutputPort::iarmAudioOutHotPlugHandler               },
        { IARM_BUS_DSMGR_EVENT_ATMOS_CAPS_CHANGED,                    &IARMGroupAudioOutputPort::iarmDolbyAtmosCapabilitiesChangedHandler },
        { IARM_BUS_DSMGR_EVENT_AUDIO_PORT_STATE,                      &IARMGroupAudioOutputPort::iarmAudioPortStateChangedHandler         },
        { IARM_BUS_DSMGR_EVENT_AUDIO_MODE,                            &IARMGroupAudioOutputPort::iarmAudioModeEventHandler                },
        { IARM_BUS_DSMGR_EVENT_AUDIO_LEVEL_CHANGED,                   &IARMGroupAudioOutputPort::iarmAudioLevelChangedEventHandler        },
        { IARM_BUS_DSMGR_EVENT_AUDIO_FORMAT_UPDATE,                   &IARMGroupAudioOutputPort::iarmAudioFormatUpdateHandler             },
    };
};

class IARMGroupComposite {
public:
    static bool RegisterIarmEvents()
    {
        return registerIarmEvents(handlers);
    }

    static bool UnRegisterIarmEvents()
    {
        return unregisterIarmEvents(handlers);
    }

private:
    static void iarmCompositeInHotPlugHandler(const char* owner, IARM_EventId_t eventId, void* data, size_t)
    {
        INT_INFO("IARM_BUS_DSMGR_EVENT_COMPOSITE_IN_HOTPLUG received owner = %s, eventId = %d", owner, eventId);

        if (!isValidOwner(owner)) {
            return;
        }

        auto* eventData = static_cast<IARM_Bus_DSMgr_EventData_t*>(data);

        if (eventData) {
            dsCompositeInPort_t compositePort = eventData->data.composite_in_connect.port;
            bool isConnected                  = eventData->data.composite_in_connect.isPortConnected;
            IarmImpl::Dispatch([compositePort, isConnected](ICompositeInEvents* listener) {
                listener->OnCompositeInHotPlug(compositePort, isConnected);
            });
        } else {
            INT_ERROR("Invalid data received for Composite Status Handler in iarmCompositeInHotPlugHandler");
        }
    }

    static void iarmCompositeInSignalStatusHandler(const char* owner, IARM_EventId_t eventId, void* data, size_t)
    {
        INT_INFO("IARM_BUS_DSMGR_EVENT_COMPOSITE_IN_SIGNAL_STATUS received owner = %s, eventId = %d", owner, eventId);

        if (!isValidOwner(owner)) {
            return;
        }

        auto* eventData = static_cast<IARM_Bus_DSMgr_EventData_t*>(data);

        if (eventData) {
            dsCompositeInPort_t compositePort         = eventData->data.composite_in_sig_status.port;
            dsCompInSignalStatus_t compositeSigStatus = eventData->data.composite_in_sig_status.status;

            IarmImpl::Dispatch([compositePort, compositeSigStatus](ICompositeInEvents* listener) {
                listener->OnCompositeInSignalStatus(compositePort, compositeSigStatus);
            });
        } else {
            INT_ERROR("Invalid data received for Composite Status Handler in iarmCompositeInSignalStatusHandler");
        }
    }

    static void iarmCompositeInStatusHandler(const char* owner, IARM_EventId_t eventId, void* data, size_t)
    {
        INT_INFO("IARM_BUS_DSMGR_EVENT_COMPOSITE_IN_STATUS received owner = %s, eventId = %d", owner, eventId);

        if (!isValidOwner(owner)) {
            return;
        }

        auto* eventData = static_cast<IARM_Bus_DSMgr_EventData_t*>(data);

        if (eventData) {
            dsCompositeInPort_t compositePort = eventData->data.composite_in_status.port;
            bool isPresented                  = eventData->data.composite_in_status.isPresented;
            IarmImpl::Dispatch([compositePort, isPresented](ICompositeInEvents* listener) {
                listener->OnCompositeInStatus(compositePort, isPresented);
            });
        } else {
            INT_ERROR("Invalid data received for Composite Status Handler in iarmCompositeInStatusHandler");
        }
    }

    static void iarmCompositeInVideoModeUpdateHandler(const char* owner, IARM_EventId_t eventId, void* data, size_t)
    {
        INT_INFO("IARM_BUS_DSMGR_EVENT_COMPOSITE_IN_VIDEO_MODE_UPDATE received owner = %s, eventId = %d", owner, eventId);
        if (!isValidOwner(owner)) {
            return;
        }

        auto* eventData = static_cast<IARM_Bus_DSMgr_EventData_t*>(data);

        if (eventData) {
            dsCompositeInPort_t compositePort = eventData->data.composite_in_video_mode.port;

            dsVideoPortResolution_t videoResolution {};

            videoResolution.name[0]          = '\0';
            videoResolution.aspectRatio      = dsVIDEO_ASPECT_RATIO_MAX;
            videoResolution.stereoScopicMode = dsVIDEO_SSMODE_UNKNOWN;
            videoResolution.pixelResolution  = eventData->data.composite_in_video_mode.resolution.pixelResolution;
            videoResolution.interlaced       = eventData->data.composite_in_video_mode.resolution.interlaced;
            videoResolution.frameRate        = eventData->data.composite_in_video_mode.resolution.frameRate;

            IarmImpl::Dispatch([compositePort, videoResolution](ICompositeInEvents* listener) {
                listener->OnCompositeInVideoModeUpdate(compositePort, videoResolution);
            });
        } else {
            INT_ERROR("Invalid data received for Composite Video Mode Update in iarmCompositeInVideoModeUpdateHandler");
        }
    }

private:
    static constexpr EventHandlerMapping handlers[] = {
        { IARM_BUS_DSMGR_EVENT_COMPOSITE_IN_HOTPLUG,           &IARMGroupComposite::iarmCompositeInHotPlugHandler         },
        { IARM_BUS_DSMGR_EVENT_COMPOSITE_IN_SIGNAL_STATUS,     &IARMGroupComposite::iarmCompositeInSignalStatusHandler    },
        { IARM_BUS_DSMGR_EVENT_COMPOSITE_IN_STATUS,            &IARMGroupComposite::iarmCompositeInStatusHandler          },
        { IARM_BUS_DSMGR_EVENT_COMPOSITE_IN_VIDEO_MODE_UPDATE, &IARMGroupComposite::iarmCompositeInVideoModeUpdateHandler },
    };
};

class IARMGroupDisplay {
public:
    static bool RegisterIarmEvents()
    {
        return registerIarmEvents(handlers);
    }

    static bool UnRegisterIarmEvents()
    {
        return unregisterIarmEvents(handlers);
    }

private:
    static void iarmDisplayDisplayRxSense(const char* owner, IARM_EventId_t eventId, void* data, size_t)
    {
        INT_INFO("IARM_BUS_DSMGR_EVENT_RX_SENSE received owner = %s, eventId = %d", owner, eventId);

        if (!isValidOwner(owner)) {
            return;
        }

        auto* eventData = static_cast<IARM_Bus_DSMgr_EventData_t*>(data);

        if (eventData) {
            dsDisplayEvent_t displayStatusEvent = static_cast<dsDisplayEvent_t>(eventData->data.hdmi_rxsense.status);
            IarmImpl::Dispatch([displayStatusEvent](IDisplayEvents* listener) {
                listener->OnDisplayRxSense(displayStatusEvent);
            });
        } else {
            INT_ERROR("Invalid data received for Composite Status Handler in iarmDisplayDisplayRxSense");
        }
    }

private:
    static constexpr EventHandlerMapping handlers[] = {
        { IARM_BUS_DSMGR_EVENT_RX_SENSE,    &IARMGroupDisplay::iarmDisplayDisplayRxSense   }
    };
};

class IARMGroupDisplayDevice {
public:
    static bool RegisterIarmEvents()
    {
        IARM_Result_t result = IARM_Bus_RegisterEventHandler(IARM_BUS_DSMGR_NAME, IARM_BUS_DSMGR_EVENT_HDMI_HOTPLUG,
            &IARMGroupDisplayDevice::iarmDisplayHDMIHotPlugHandler);

        if (IARM_RESULT_SUCCESS != result) {
            INT_ERROR("Failed to register IARM event handler for IARM_BUS_DSMGR_EVENT_HDMI_HOTPLUG");
        }
        return (IARM_RESULT_SUCCESS == result);
    }

    static bool UnRegisterIarmEvents()
    {
        IARM_Result_t result = IARM_Bus_UnRegisterEventHandler(IARM_BUS_DSMGR_NAME, IARM_BUS_DSMGR_EVENT_HDMI_HOTPLUG);
        if (IARM_RESULT_SUCCESS != result) {
            INT_ERROR("Failed to unregister IARM event handler for IARM_BUS_DSMGR_EVENT_HDMI_HOTPLUG");
        }
        return (IARM_RESULT_SUCCESS == result);
    }

private:
    static void iarmDisplayHDMIHotPlugHandler(const char* owner, IARM_EventId_t eventId, void* data, size_t)
    {
        INT_INFO("IARM_BUS_DSMGR_EVENT_HDMI_HOTPLUG received owner = %s, eventId = %d", owner, eventId);

        if (!isValidOwner(owner)) {
            return;
        }

        auto* eventData = static_cast<IARM_Bus_DSMgr_EventData_t*>(data);

        if (eventData) {
            dsDisplayEvent_t displayEvent = static_cast<dsDisplayEvent_t>(eventData->data.hdmi_hpd.event);

            IarmImpl::Dispatch([displayEvent](IDisplayDeviceEvents* listener) {
                listener->OnDisplayHDMIHotPlug(displayEvent);
            });
        } else {
            INT_ERROR("Invalid data received for HDMI (out) hot plug change");
        }
    }
}; /* IARMGroupDisplayDevice */

class IARMGroupHdmiIn {
public:
    static bool RegisterIarmEvents()
    {
        return registerIarmEvents(handlers);
    }

    static bool UnRegisterIarmEvents()
    {
        return unregisterIarmEvents(handlers);
    }

private:
    static void iarmHdmiInEventHotPlugHandler(const char* owner, IARM_EventId_t eventId, void* data, size_t)
    {
        INT_INFO("IARM_BUS_DSMGR_EVENT_HDMI_IN_HOTPLUG received owner = %s, eventId = %d", owner, eventId);

        if (!isValidOwner(owner)) {
            return;
        }

        auto* eventData = static_cast<IARM_Bus_DSMgr_EventData_t*>(data);

        if (eventData) {
            dsHdmiInPort_t port = eventData->data.hdmi_in_connect.port;
            bool isConnected    = eventData->data.hdmi_in_connect.isPortConnected;

            IarmImpl::Dispatch([port, isConnected](IHdmiInEvents* listener) {
                listener->OnHdmiInEventHotPlug(port, isConnected);
            });
        } else {
            INT_ERROR("Invalid data received for HdmiIn hot plug");
        }
    };

    static void iarmHdmiInEventSignalStatusHandler(const char* owner, IARM_EventId_t eventId, void* data, size_t)
    {
        INT_INFO("IARM_BUS_DSMGR_EVENT_HDMI_IN_SIGNAL_STATUS received owner = %s, eventId = %d", owner, eventId);

        if (!isValidOwner(owner)) {
            return;
        }

        auto* eventData = static_cast<IARM_Bus_DSMgr_EventData_t*>(data);

        if (eventData) {
            dsHdmiInPort_t port              = eventData->data.hdmi_in_sig_status.port;
            dsHdmiInSignalStatus_t sigStatus = eventData->data.hdmi_in_sig_status.status;

            IarmImpl::Dispatch([port, sigStatus](IHdmiInEvents* listener) {
                listener->OnHdmiInEventSignalStatus(port, sigStatus);
            });
        } else {
            INT_ERROR("Invalid data received for HdmiIn signal status");
        }
    };

    static void iarmHdmiInEventStatusHandler(const char* owner, IARM_EventId_t eventId, void* data, size_t)
    {
        INT_INFO("IARM_BUS_DSMGR_EVENT_HDMI_IN_STATUS received owner = %s, eventId = %d", owner, eventId);

        if (!isValidOwner(owner)) {
            return;
        }

        auto* eventData = static_cast<IARM_Bus_DSMgr_EventData_t*>(data);

        if (eventData) {
            dsHdmiInPort_t activePort = eventData->data.hdmi_in_status.port;
            bool isPresented          = eventData->data.hdmi_in_status.isPresented;

            IarmImpl::Dispatch([activePort, isPresented](IHdmiInEvents* listener) {
                listener->OnHdmiInEventStatus(activePort, isPresented);
            });
        } else {
            INT_ERROR("Invalid data received for HdmiIn event status");
        }
    };

    static void iarmHdmiInVideoModeUpdateHandler(const char* owner, IARM_EventId_t eventId, void* data, size_t)
    {
        INT_INFO("IARM_BUS_DSMGR_EVENT_HDMI_IN_VIDEO_MODE_UPDATE received owner = %s, eventId = %d", owner, eventId);

        if (!isValidOwner(owner)) {
            return;
        }

        auto* eventData = static_cast<IARM_Bus_DSMgr_EventData_t*>(data);

        if (eventData) {
            dsHdmiInPort_t port = eventData->data.hdmi_in_video_mode.port;
            dsVideoPortResolution_t res;

            res.name[0]          = '\0';
            res.aspectRatio      = dsVIDEO_ASPECT_RATIO_MAX;
            res.stereoScopicMode = dsVIDEO_SSMODE_UNKNOWN;
            res.pixelResolution  = eventData->data.hdmi_in_video_mode.resolution.pixelResolution;
            res.interlaced       = eventData->data.hdmi_in_video_mode.resolution.interlaced;
            res.frameRate        = eventData->data.hdmi_in_video_mode.resolution.frameRate;

            IarmImpl::Dispatch([port, res](IHdmiInEvents* listener) {
                listener->OnHdmiInVideoModeUpdate(port, res);
            });
        } else {
            INT_ERROR("Invalid data received for HdmiIn video mode update");
        }
    };

    static void iarmHdmiInAllmStatusHandler(const char* owner, IARM_EventId_t eventId, void* data, size_t)
    {
        INT_INFO("IARM_BUS_DSMGR_EVENT_HDMI_IN_ALLM_STATUS received owner = %s, eventId = %d", owner, eventId);

        if (!isValidOwner(owner)) {
            return;
        }

        auto* eventData = static_cast<IARM_Bus_DSMgr_EventData_t*>(data);

        if (eventData) {
            dsHdmiInPort_t port = eventData->data.hdmi_in_allm_mode.port;
            bool allmStatus     = eventData->data.hdmi_in_allm_mode.allm_mode;

            IarmImpl::Dispatch([port, allmStatus](IHdmiInEvents* listener) {
                listener->OnHdmiInAllmStatus(port, allmStatus);
            });
        } else {
            INT_ERROR("Invalid data received for HdmiIn allm status");
        }
    };

    static void iarmHdmiInVRRStatusHandler(const char* owner, IARM_EventId_t eventId, void* data, size_t)
    {
        INT_INFO("IARM_BUS_DSMGR_EVENT_HDMI_IN_VRR_STATUS received owner = %s, eventId = %d", owner, eventId);

        if (!isValidOwner(owner)) {
            return;
        }

        auto* eventData = static_cast<IARM_Bus_DSMgr_EventData_t*>(data);

        if (eventData) {
            dsHdmiInPort_t port = eventData->data.hdmi_in_vrr_mode.port;
            dsVRRType_t vrrType = eventData->data.hdmi_in_vrr_mode.vrr_type;

            IarmImpl::Dispatch([port, vrrType](IHdmiInEvents* listener) {
                listener->OnHdmiInVRRStatus(port, vrrType);
            });

        } else {
            INT_ERROR("Invalid data received for HdmiIn vrr status");
        }
    };

    static void iarmHdmiInAVIContentTypeHandler(const char* owner, IARM_EventId_t eventId, void* data, size_t)
    {
        INT_INFO("IARM_BUS_DSMGR_EVENT_HDMI_IN_AVI_CONTENT_TYPE received owner = %s, eventId = %d", owner, eventId);

        if (!isValidOwner(owner)) {
            return;
        }

        auto* eventData = static_cast<IARM_Bus_DSMgr_EventData_t*>(data);

        if (eventData) {
            dsHdmiInPort_t port     = eventData->data.hdmi_in_content_type.port;
            dsAviContentType_t type = eventData->data.hdmi_in_content_type.aviContentType;

            IarmImpl::Dispatch([port, type](IHdmiInEvents* listener) {
                listener->OnHdmiInAVIContentType(port, type);
            });
        } else {
            INT_ERROR("Invalid data received for HdmiIn avi content type");
        }
    };

    static void iarmHdmiInAVLatencyHandler(const char* owner, IARM_EventId_t eventId, void* data, size_t)
    {
        INT_INFO("IARM_BUS_DSMGR_EVENT_HDMI_IN_AV_LATENCY received owner = %s, eventId = %d", owner, eventId);

        if (!isValidOwner(owner)) {
            return;
        }

        auto* eventData = static_cast<IARM_Bus_DSMgr_EventData_t*>(data);

        if (eventData) {
            int audioDelay = eventData->data.hdmi_in_av_latency.audio_output_delay;
            int videoDelay = eventData->data.hdmi_in_av_latency.video_latency;

            IarmImpl::Dispatch([audioDelay, videoDelay](IHdmiInEvents* listener) {
                listener->OnHdmiInAVLatency(audioDelay, videoDelay);
            });
        } else {
            INT_ERROR("Invalid data received for HdmiIn av latency");
        }
    };

private:
    static constexpr EventHandlerMapping handlers[] = {
        { IARM_BUS_DSMGR_EVENT_HDMI_IN_HOTPLUG,           &IARMGroupHdmiIn::iarmHdmiInEventHotPlugHandler      },
        { IARM_BUS_DSMGR_EVENT_HDMI_IN_SIGNAL_STATUS,     &IARMGroupHdmiIn::iarmHdmiInEventSignalStatusHandler },
        { IARM_BUS_DSMGR_EVENT_HDMI_IN_STATUS,            &IARMGroupHdmiIn::iarmHdmiInEventStatusHandler       },
        { IARM_BUS_DSMGR_EVENT_HDMI_IN_VIDEO_MODE_UPDATE, &IARMGroupHdmiIn::iarmHdmiInVideoModeUpdateHandler   },
        { IARM_BUS_DSMGR_EVENT_HDMI_IN_ALLM_STATUS,       &IARMGroupHdmiIn::iarmHdmiInAllmStatusHandler        },
        { IARM_BUS_DSMGR_EVENT_HDMI_IN_VRR_STATUS,        &IARMGroupHdmiIn::iarmHdmiInVRRStatusHandler         },
        { IARM_BUS_DSMGR_EVENT_HDMI_IN_AVI_CONTENT_TYPE,  &IARMGroupHdmiIn::iarmHdmiInAVIContentTypeHandler    },
        { IARM_BUS_DSMGR_EVENT_HDMI_IN_AV_LATENCY,        &IARMGroupHdmiIn::iarmHdmiInAVLatencyHandler         }
    };
}; // IARMGroupHdmiIn

/* static data */
constexpr EventHandlerMapping IARMGroupHdmiIn::handlers[];
constexpr EventHandlerMapping IARMGroupVideoDevice::handlers[];
constexpr EventHandlerMapping IARMGroupVideoOutputPort::handlers[];
constexpr EventHandlerMapping IARMGroupAudioOutputPort::handlers[];
constexpr EventHandlerMapping IARMGroupComposite::handlers[];
constexpr EventHandlerMapping IARMGroupDisplay::handlers[];

IarmImpl::CallbackList<IHdmiInEvents*, IARMGroupHdmiIn> IarmImpl::s_hdmiInListeners;
IarmImpl::CallbackList<IVideoDeviceEvents*, IARMGroupVideoDevice> IarmImpl::s_videoDeviceListeners;
IarmImpl::CallbackList<IVideoOutputPortEvents*, IARMGroupVideoOutputPort> IarmImpl::s_videoOutputPortListeners;
IarmImpl::CallbackList<IAudioOutputPortEvents*, IARMGroupAudioOutputPort> IarmImpl::s_audioOutputPortListeners;
IarmImpl::CallbackList<ICompositeInEvents*, IARMGroupComposite> IarmImpl::s_compositeListeners;
IarmImpl::CallbackList<IDisplayEvents*, IARMGroupDisplay> IarmImpl::s_displayListeners;
IarmImpl::CallbackList<IDisplayDeviceEvents*, IARMGroupDisplayDevice> IarmImpl::s_displayDeviceListeners;

// Per-component init completion tracking
std::mutex IarmImpl::s_init_mutex;

std::condition_variable IarmImpl::s_videoPortInitComplete;
bool IarmImpl::s_videoPortInitialized = false;
bool IarmImpl::s_videoPortInitFailed = false;

std::condition_variable IarmImpl::s_audioPortInitComplete;
bool IarmImpl::s_audioPortInitialized = false;
bool IarmImpl::s_audioPortInitFailed = false;

std::condition_variable IarmImpl::s_videoDeviceInitComplete;
bool IarmImpl::s_videoDeviceInitialized = false;
bool IarmImpl::s_videoDeviceInitFailed = false;

std::condition_variable IarmImpl::s_displayInitComplete;
bool IarmImpl::s_displayInitialized = false;
bool IarmImpl::s_displayInitFailed = false;

IarmImpl::~IarmImpl()
{
    s_hdmiInListeners.Release();
    s_videoDeviceListeners.Release();
    s_videoOutputPortListeners.Release();
    s_audioOutputPortListeners.Release();
    s_compositeListeners.Release();
    s_displayListeners.Release();
    s_displayDeviceListeners.Release();
}

template <typename T, typename F>
/* static */ void IarmImpl::Dispatch(const std::list<std::pair<T*, std::string>>& listeners, F&& fn)
{
    std::stringstream ss;

    for (auto& pair : listeners) {
        // pair.first is the listener
        // pair.second is the clientName

        auto start = std::chrono::steady_clock::now();

        fn(pair.first);

        auto end     = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);
        ss << "\t client= " << pair.second << " @ " << pair.first << ", elapsed = " << elapsed.count() << " ms\n";
    }

    INT_INFO("%s Dispatch done to %zu listeners\n%s", typeid(T).name(), listeners.size(), ss.str().c_str());
}

dsError_t IarmImpl::Register(IHdmiInEvents* listener, const std::string& clientName)
{
    return s_hdmiInListeners.Register(listener, clientName);
}

dsError_t IarmImpl::UnRegister(IHdmiInEvents* listener)
{
    return s_hdmiInListeners.UnRegister(listener);
}

// Dispatcher for IHdmiInEvents
/* static */ void IarmImpl::Dispatch(std::function<void(IHdmiInEvents* listener)>&& fn)
{
    std::lock_guard<std::mutex> lock(s_hdmiInListeners.Mutex());
    Dispatch(s_hdmiInListeners, std::move(fn));
}

dsError_t IarmImpl::Register(IVideoDeviceEvents* listener, const std::string& clientName)
{
    return s_videoDeviceListeners.Register(listener, clientName);
}

dsError_t IarmImpl::UnRegister(IVideoDeviceEvents* listener)
{
    return s_videoDeviceListeners.UnRegister(listener);
}

// Dispatcher for IARMGroupVideoDevice
/* static */ void IarmImpl::Dispatch(std::function<void(IVideoDeviceEvents* listener)>&& fn)
{
    if (!WaitForVideoDeviceInit()) {
        return;
    }
    
    std::lock_guard<std::mutex> lock(s_videoDeviceListeners.Mutex());
    Dispatch(s_videoDeviceListeners, std::move(fn));
}

dsError_t IarmImpl::Register(IVideoOutputPortEvents* listener, const std::string& clientName)
{
    return s_videoOutputPortListeners.Register(listener, clientName);
}

dsError_t IarmImpl::UnRegister(IVideoOutputPortEvents* listener)
{
    return s_videoOutputPortListeners.UnRegister(listener);
}

// Dispatcher for IVideoOutputPortEvents
/* static */ void IarmImpl::Dispatch(std::function<void(IVideoOutputPortEvents* listener)>&& fn)
{
    if (!WaitForVideoPortInit()) {
        return;
    }
    
    std::lock_guard<std::mutex> lock(s_videoOutputPortListeners.Mutex());
    Dispatch(s_videoOutputPortListeners, std::move(fn));
}

dsError_t IarmImpl::Register(IAudioOutputPortEvents* listener, const std::string& clientName)
{
    return s_audioOutputPortListeners.Register(listener, clientName);
}

dsError_t IarmImpl::UnRegister(IAudioOutputPortEvents* listener)
{
    return s_audioOutputPortListeners.UnRegister(listener);
}

// Dispatcher for IAudioOutputPortEvents
/* static */ void IarmImpl::Dispatch(std::function<void(IAudioOutputPortEvents* listener)>&& fn)
{
    if (!WaitForAudioPortInit()) {
        return;
    }
    
    std::lock_guard<std::mutex> lock(s_audioOutputPortListeners.Mutex());
    Dispatch(s_audioOutputPortListeners, std::move(fn));
}

dsError_t IarmImpl::Register(ICompositeInEvents* listener, const std::string& clientName)
{
    return s_compositeListeners.Register(listener, clientName);
}

dsError_t IarmImpl::UnRegister(ICompositeInEvents* listener)
{
    return s_compositeListeners.UnRegister(listener);
}

// Dispatcher for IARMGroupComposite
/* static */ void IarmImpl::Dispatch(std::function<void(ICompositeInEvents* listener)>&& fn)
{
    std::lock_guard<std::mutex> lock(s_compositeListeners.Mutex());
    Dispatch(s_compositeListeners, std::move(fn));
}

dsError_t IarmImpl::Register(IDisplayEvents* listener, const std::string& clientName)
{
    return s_displayListeners.Register(listener, clientName);
}

dsError_t IarmImpl::UnRegister(IDisplayEvents* listener)
{
    return s_displayListeners.UnRegister(listener);
}

// Dispatcher for IARMGroupDisplay
/* static */ void IarmImpl::Dispatch(std::function<void(IDisplayEvents* listener)>&& fn)
{
    if (!WaitForDisplayInit()) {
        return;
    }
    
    std::lock_guard<std::mutex> lock(s_displayListeners.Mutex());
    Dispatch(s_displayListeners, std::move(fn));
}

dsError_t IarmImpl::Register(IDisplayDeviceEvents* listener, const std::string& clientName)
{
    return s_displayDeviceListeners.Register(listener, clientName);
}

dsError_t IarmImpl::UnRegister(IDisplayDeviceEvents* listener)
{
    return s_displayDeviceListeners.UnRegister(listener);
}

// Dispatcher for IDisplayDeviceEvents
/* static */ void IarmImpl::Dispatch(std::function<void(IDisplayDeviceEvents* listener)>&& fn)
{
    if (!WaitForDisplayInit()) {
        return;
    }
    
    std::lock_guard<std::mutex> lock(s_displayDeviceListeners.Mutex());
    Dispatch(s_displayDeviceListeners, std::move(fn));
}

// Wait methods - each dispatcher waits for its specific component init
// Returns immediately if init succeeded, failed, or is cancelled

bool IarmImpl::WaitForVideoPortInit()
{
    std::unique_lock<std::mutex> lock(s_init_mutex);
    if (!s_videoPortInitialized && !s_videoPortInitFailed) {
        INT_INFO("VideoPort dispatcher waiting for dsVideoPortInit() to complete...");
        s_videoPortInitComplete.wait(lock, []() { return s_videoPortInitialized || s_videoPortInitFailed; });
        if (s_videoPortInitialized) {
            INT_INFO("VideoPort dispatcher resumed after dsVideoPortInit() completed");
        } else {
            INT_INFO("VideoPort dispatcher resumed - init failed, skipping callbacks");
        }
    }
    return s_videoPortInitialized;
}

bool IarmImpl::WaitForAudioPortInit()
{
    std::unique_lock<std::mutex> lock(s_init_mutex);
    if (!s_audioPortInitialized && !s_audioPortInitFailed) {
        INT_INFO("AudioPort dispatcher waiting for dsAudioPortInit() to complete...");
        s_audioPortInitComplete.wait(lock, []() { return s_audioPortInitialized || s_audioPortInitFailed; });
        if (s_audioPortInitialized) {
            INT_INFO("AudioPort dispatcher resumed after dsAudioPortInit() completed");
        } else {
            INT_INFO("AudioPort dispatcher resumed - init failed, skipping callbacks");
        }
    }
    return s_audioPortInitialized;
}

bool IarmImpl::WaitForVideoDeviceInit()
{
    std::unique_lock<std::mutex> lock(s_init_mutex);
    if (!s_videoDeviceInitialized && !s_videoDeviceInitFailed) {
        INT_INFO("VideoDevice dispatcher waiting for dsVideoDeviceInit() to complete...");
        s_videoDeviceInitComplete.wait(lock, []() { return s_videoDeviceInitialized || s_videoDeviceInitFailed; });
        if (s_videoDeviceInitialized) {
            INT_INFO("VideoDevice dispatcher resumed after dsVideoDeviceInit() completed");
        } else {
            INT_INFO("VideoDevice dispatcher resumed - init failed, skipping callbacks");
        }
    }
    return s_videoDeviceInitialized;
}

bool IarmImpl::WaitForDisplayInit()
{
    std::unique_lock<std::mutex> lock(s_init_mutex);
    if (!s_displayInitialized && !s_displayInitFailed) {
        INT_INFO("Display dispatcher waiting for dsDisplayInit() to complete...");
        s_displayInitComplete.wait(lock, []() { return s_displayInitialized || s_displayInitFailed; });
        if (s_displayInitialized) {
            INT_INFO("Display dispatcher resumed after dsDisplayInit() completed");
        } else {
            INT_INFO("Display dispatcher resumed - init failed, skipping callbacks");
        }
    }
    return s_displayInitialized;
}

// Signal methods - called after each component init completes

void IarmImpl::SignalVideoPortInitComplete()
{
    {
        std::lock_guard<std::mutex> lock(s_init_mutex);
        s_videoPortInitialized = true;
        INT_INFO("dsVideoPortInit() completed, signaling VideoPort dispatcher");
    }
    s_videoPortInitComplete.notify_all();
}

void IarmImpl::SignalAudioPortInitComplete()
{
    {
        std::lock_guard<std::mutex> lock(s_init_mutex);
        s_audioPortInitialized = true;
        INT_INFO("dsAudioPortInit() completed, signaling AudioPort dispatcher");
    }
    s_audioPortInitComplete.notify_all();
}

void IarmImpl::SignalVideoDeviceInitComplete()
{
    {
        std::lock_guard<std::mutex> lock(s_init_mutex);
        s_videoDeviceInitialized = true;
        INT_INFO("dsVideoDeviceInit() completed, signaling VideoDevice dispatcher");
    }
    s_videoDeviceInitComplete.notify_all();
}

void IarmImpl::SignalDisplayInitComplete()
{
    {
        std::lock_guard<std::mutex> lock(s_init_mutex);
        s_displayInitialized = true;
        INT_INFO("dsDisplayInit() completed, signaling Display dispatcher");
    }
    s_displayInitComplete.notify_all();
}

// Failure signal methods - called when init fails to unblock waiters

void IarmImpl::SignalVideoPortInitFailed()
{
    {
        std::lock_guard<std::mutex> lock(s_init_mutex);
        s_videoPortInitFailed = true;
        INT_INFO("dsVideoPortInit() failed, unblocking VideoPort dispatcher");
    }
    s_videoPortInitComplete.notify_all();
}

void IarmImpl::SignalAudioPortInitFailed()
{
    {
        std::lock_guard<std::mutex> lock(s_init_mutex);
        s_audioPortInitFailed = true;
        INT_INFO("dsAudioPortInit() failed, unblocking AudioPort dispatcher");
    }
    s_audioPortInitComplete.notify_all();
}

void IarmImpl::SignalVideoDeviceInitFailed()
{
    {
        std::lock_guard<std::mutex> lock(s_init_mutex);
        s_videoDeviceInitFailed = true;
        INT_INFO("dsVideoDeviceInit() failed, unblocking VideoDevice dispatcher");
    }
    s_videoDeviceInitComplete.notify_all();
}

void IarmImpl::SignalDisplayInitFailed()
{
    {
        std::lock_guard<std::mutex> lock(s_init_mutex);
        s_displayInitFailed = true;
        INT_INFO("dsDisplayInit() failed, unblocking Display dispatcher");
    }
    s_displayInitComplete.notify_all();
}

} // namespace device
