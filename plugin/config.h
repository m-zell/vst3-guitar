// Names and properties of the plugin, read by iPlug2
#define PLUG_NAME "ZAT Amp Sim" // short for Zell Audio Tech Amp Simulation
#define PLUG_MFR "Zell Audio Tech"
#define PLUG_VERSION_HEX 0x00000100
#define PLUG_VERSION_STR "0.1.0"
// Hosts recognise the plugin in saved projects by these two codes, so they must never change after a release
#define PLUG_UNIQUE_ID 'ZAmp'
#define PLUG_MFR_ID 'ZlAT'
#define PLUG_URL_STR "https://github.com/m-zell/vst3-guitar"
#define PLUG_EMAIL_STR ""
#define PLUG_COPYRIGHT_STR "Copyright 2026 m-zell"
#define PLUG_CLASS_NAME GuitarPlugin

#define BUNDLE_NAME "ZATAmpSim"
#define BUNDLE_MFR "ZellAudioTech"
#define BUNDLE_DOMAIN "com"
#define SHARED_RESOURCES_SUBPATH "ZATAmpSim"

// Mono or stereo in, a stereo mix and four auxiliary stereo buses out. Audio Unit effects only get the mix, because
// hosts such as Logic offer several outputs for instruments only
#ifdef AU_API
    #define PLUG_CHANNEL_IO "1-2 2-2"
#else
    #define PLUG_CHANNEL_IO "1-2.2.2.2.2 2-2.2.2.2.2"
#endif

#define PLUG_LATENCY 0
#define PLUG_TYPE 0
#define PLUG_DOES_MIDI_IN 0
#define PLUG_DOES_MIDI_OUT 0
#define PLUG_DOES_MPE 0
#define PLUG_DOES_STATE_CHUNKS 1
#define PLUG_HAS_UI 1
#define PLUG_WIDTH 1140
#define PLUG_HEIGHT 744
#define PLUG_FPS 60
#define PLUG_SHARED_RESOURCES 0
#define PLUG_HOST_RESIZE 0

#define AUV2_ENTRY ZATAmpSim_Entry
#define AUV2_ENTRY_STR "ZATAmpSim_Entry"
#define AUV2_FACTORY ZATAmpSim_Factory
#define AUV2_VIEW_CLASS ZATAmpSim_View
#define AUV2_VIEW_CLASS_STR "ZATAmpSim_View"

#define VST3_SUBCATEGORY "Fx|Distortion"

#define ROBOTO_FN "Roboto-Regular.ttf"
#define ROBOTO_MEDIUM_FN "Roboto-Medium.ttf"
