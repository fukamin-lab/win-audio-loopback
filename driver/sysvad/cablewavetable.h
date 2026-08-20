/*++

Copyright (c) 2026 Fukamin Lab

Module Name:

    cablewavetable.h

Abstract:

    Minimal WaveRT tables for two independent stereo virtual audio cables.

--*/

#ifndef _WVAC_CABLE_WAVE_TABLE_H_
#define _WVAC_CABLE_WAVE_TABLE_H_

#define WVAC_CHANNELS              2
#define WVAC_BITS_PER_SAMPLE       16
#define WVAC_SAMPLE_RATE           48000
#define WVAC_BLOCK_ALIGN           4
#define WVAC_AVERAGE_BYTES         192000

#define DECLARE_CABLE_RENDER_FORMATS(Prefix)                                      \
static KSDATAFORMAT_WAVEFORMATEXTENSIBLE Prefix##SupportedFormats[] =             \
{                                                                                 \
    {                                                                             \
        {                                                                         \
            sizeof(KSDATAFORMAT_WAVEFORMATEXTENSIBLE),                            \
            0, 0, 0,                                                              \
            STATICGUIDOF(KSDATAFORMAT_TYPE_AUDIO),                                \
            STATICGUIDOF(KSDATAFORMAT_SUBTYPE_PCM),                               \
            STATICGUIDOF(KSDATAFORMAT_SPECIFIER_WAVEFORMATEX)                     \
        },                                                                        \
        {                                                                         \
            {                                                                     \
                WAVE_FORMAT_EXTENSIBLE, WVAC_CHANNELS, WVAC_SAMPLE_RATE,           \
                WVAC_AVERAGE_BYTES, WVAC_BLOCK_ALIGN, WVAC_BITS_PER_SAMPLE,        \
                sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX)                \
            },                                                                    \
            WVAC_BITS_PER_SAMPLE, KSAUDIO_SPEAKER_STEREO,                         \
            STATICGUIDOF(KSDATAFORMAT_SUBTYPE_PCM)                                \
        }                                                                         \
    }                                                                             \
};                                                                                \
static MODE_AND_DEFAULT_FORMAT Prefix##SupportedModes[] =                         \
{                                                                                 \
    { STATIC_AUDIO_SIGNALPROCESSINGMODE_DEFAULT,                                  \
      &Prefix##SupportedFormats[0].DataFormat },                                   \
    { STATIC_AUDIO_SIGNALPROCESSINGMODE_RAW,                                      \
      &Prefix##SupportedFormats[0].DataFormat },                                   \
    { STATIC_AUDIO_SIGNALPROCESSINGMODE_COMMUNICATIONS,                           \
      &Prefix##SupportedFormats[0].DataFormat },                                   \
};                                                                                \
static PIN_DEVICE_FORMATS_AND_MODES Prefix##FormatsAndModes[] =                   \
{                                                                                 \
    { SystemRenderPin, Prefix##SupportedFormats,                                  \
      SIZEOF_ARRAY(Prefix##SupportedFormats), Prefix##SupportedModes,              \
      SIZEOF_ARRAY(Prefix##SupportedModes) },                                      \
    { BridgePin, NULL, 0, NULL, 0 },                                               \
}

#define DECLARE_CABLE_CAPTURE_FORMATS(Prefix)                                     \
static KSDATAFORMAT_WAVEFORMATEXTENSIBLE Prefix##SupportedFormats[] =             \
{                                                                                 \
    {                                                                             \
        {                                                                         \
            sizeof(KSDATAFORMAT_WAVEFORMATEXTENSIBLE),                            \
            0, 0, 0,                                                              \
            STATICGUIDOF(KSDATAFORMAT_TYPE_AUDIO),                                \
            STATICGUIDOF(KSDATAFORMAT_SUBTYPE_PCM),                               \
            STATICGUIDOF(KSDATAFORMAT_SPECIFIER_WAVEFORMATEX)                     \
        },                                                                        \
        {                                                                         \
            {                                                                     \
                WAVE_FORMAT_EXTENSIBLE, WVAC_CHANNELS, WVAC_SAMPLE_RATE,           \
                WVAC_AVERAGE_BYTES, WVAC_BLOCK_ALIGN, WVAC_BITS_PER_SAMPLE,        \
                sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX)                \
            },                                                                    \
            WVAC_BITS_PER_SAMPLE, KSAUDIO_SPEAKER_STEREO,                         \
            STATICGUIDOF(KSDATAFORMAT_SUBTYPE_PCM)                                \
        }                                                                         \
    }                                                                             \
};                                                                                \
static MODE_AND_DEFAULT_FORMAT Prefix##SupportedModes[] =                         \
{                                                                                 \
    { STATIC_AUDIO_SIGNALPROCESSINGMODE_DEFAULT,                                  \
      &Prefix##SupportedFormats[0].DataFormat },                                   \
    { STATIC_AUDIO_SIGNALPROCESSINGMODE_RAW,                                      \
      &Prefix##SupportedFormats[0].DataFormat },                                   \
    { STATIC_AUDIO_SIGNALPROCESSINGMODE_COMMUNICATIONS,                           \
      &Prefix##SupportedFormats[0].DataFormat },                                   \
};                                                                                \
static PIN_DEVICE_FORMATS_AND_MODES Prefix##FormatsAndModes[] =                   \
{                                                                                 \
    { BridgePin, NULL, 0, NULL, 0 },                                               \
    { SystemCapturePin, Prefix##SupportedFormats,                                 \
      SIZEOF_ARRAY(Prefix##SupportedFormats), Prefix##SupportedModes,              \
      SIZEOF_ARRAY(Prefix##SupportedModes) },                                      \
}

DECLARE_CABLE_RENDER_FORMATS(CableAPlayback);
DECLARE_CABLE_CAPTURE_FORMATS(CableARecording);
DECLARE_CABLE_RENDER_FORMATS(CableBPlayback);
DECLARE_CABLE_CAPTURE_FORMATS(CableBRecording);

#undef DECLARE_CABLE_RENDER_FORMATS
#undef DECLARE_CABLE_CAPTURE_FORMATS

static KSDATARANGE_AUDIO CableWaveStreamingDataRange[] =
{
    {
        {
            sizeof(KSDATARANGE_AUDIO),
            KSDATARANGE_ATTRIBUTES,
            0,
            0,
            STATICGUIDOF(KSDATAFORMAT_TYPE_AUDIO),
            STATICGUIDOF(KSDATAFORMAT_SUBTYPE_PCM),
            STATICGUIDOF(KSDATAFORMAT_SPECIFIER_WAVEFORMATEX)
        },
        WVAC_CHANNELS,
        WVAC_BITS_PER_SAMPLE,
        WVAC_BITS_PER_SAMPLE,
        WVAC_SAMPLE_RATE,
        WVAC_SAMPLE_RATE
    }
};

static PKSDATARANGE CableWaveStreamingDataRangePointers[] =
{
    PKSDATARANGE(&CableWaveStreamingDataRange[0]),
    PKSDATARANGE(&PinDataRangeAttributeList),
};

static KSDATARANGE CableWaveBridgeDataRange[] =
{
    {
        sizeof(KSDATARANGE),
        0,
        0,
        0,
        STATICGUIDOF(KSDATAFORMAT_TYPE_AUDIO),
        STATICGUIDOF(KSDATAFORMAT_SUBTYPE_ANALOG),
        STATICGUIDOF(KSDATAFORMAT_SPECIFIER_NONE)
    }
};

static PKSDATARANGE CableWaveBridgeDataRangePointers[] =
{
    &CableWaveBridgeDataRange[0],
};

static PCPROPERTY_ITEM CableWaveFilterProperties[] =
{
    {
        &KSPROPSETID_Pin,
        KSPROPERTY_PIN_PROPOSEDATAFORMAT,
        KSPROPERTY_TYPE_SET | KSPROPERTY_TYPE_GET | KSPROPERTY_TYPE_BASICSUPPORT,
        PropertyHandler_WaveFilter
    },
    {
        &KSPROPSETID_Pin,
        KSPROPERTY_PIN_PROPOSEDATAFORMAT2,
        KSPROPERTY_TYPE_GET | KSPROPERTY_TYPE_BASICSUPPORT,
        PropertyHandler_WaveFilter
    },
};

DEFINE_PCAUTOMATION_TABLE_PROP(CableWaveFilterAutomation, CableWaveFilterProperties);

static PCPIN_DESCRIPTOR CableRenderWavePins[] =
{
    {
        1, 1, 0, NULL,
        {
            0, NULL, 0, NULL,
            SIZEOF_ARRAY(CableWaveStreamingDataRangePointers),
            CableWaveStreamingDataRangePointers,
            KSPIN_DATAFLOW_IN,
            KSPIN_COMMUNICATION_SINK,
            &KSCATEGORY_AUDIO,
            NULL,
            0
        }
    },
    {
        0, 0, 0, NULL,
        {
            0, NULL, 0, NULL,
            SIZEOF_ARRAY(CableWaveBridgeDataRangePointers),
            CableWaveBridgeDataRangePointers,
            KSPIN_DATAFLOW_OUT,
            KSPIN_COMMUNICATION_NONE,
            &KSCATEGORY_AUDIO,
            NULL,
            0
        }
    },
};

static PCNODE_DESCRIPTOR CableRenderWaveNodes[] =
{
    { 0, NULL, &KSNODETYPE_DAC, NULL },
};

static PCCONNECTION_DESCRIPTOR CableRenderWaveConnections[] =
{
    { PCFILTER_NODE, KSPIN_WAVE_RENDER3_SINK_SYSTEM, KSNODE_WAVE_DAC, 1 },
    { KSNODE_WAVE_DAC, 0, PCFILTER_NODE, KSPIN_WAVE_RENDER3_SOURCE },
};

static PCFILTER_DESCRIPTOR CableRenderWaveFilterDescriptor =
{
    0,
    &CableWaveFilterAutomation,
    sizeof(PCPIN_DESCRIPTOR),
    SIZEOF_ARRAY(CableRenderWavePins),
    CableRenderWavePins,
    sizeof(PCNODE_DESCRIPTOR),
    SIZEOF_ARRAY(CableRenderWaveNodes),
    CableRenderWaveNodes,
    SIZEOF_ARRAY(CableRenderWaveConnections),
    CableRenderWaveConnections,
    0,
    NULL
};

static PCPIN_DESCRIPTOR CableCaptureWavePins[] =
{
    {
        0, 0, 0, NULL,
        {
            0, NULL, 0, NULL,
            SIZEOF_ARRAY(CableWaveBridgeDataRangePointers),
            CableWaveBridgeDataRangePointers,
            KSPIN_DATAFLOW_IN,
            KSPIN_COMMUNICATION_NONE,
            &KSCATEGORY_AUDIO,
            NULL,
            0
        }
    },
    {
        1, 1, 0, NULL,
        {
            0, NULL, 0, NULL,
            SIZEOF_ARRAY(CableWaveStreamingDataRangePointers),
            CableWaveStreamingDataRangePointers,
            KSPIN_DATAFLOW_OUT,
            KSPIN_COMMUNICATION_SINK,
            &KSCATEGORY_AUDIO,
            NULL,
            0
        }
    },
};

static PCNODE_DESCRIPTOR CableCaptureWaveNodes[] =
{
    { 0, NULL, &KSNODETYPE_ADC, NULL },
};

static PCCONNECTION_DESCRIPTOR CableCaptureWaveConnections[] =
{
    { PCFILTER_NODE, KSPIN_WAVE_BRIDGE, KSNODE_WAVE_ADC, 1 },
    { KSNODE_WAVE_ADC, 0, PCFILTER_NODE, KSPIN_WAVEIN_HOST },
};

static PCFILTER_DESCRIPTOR CableCaptureWaveFilterDescriptor =
{
    0,
    &CableWaveFilterAutomation,
    sizeof(PCPIN_DESCRIPTOR),
    SIZEOF_ARRAY(CableCaptureWavePins),
    CableCaptureWavePins,
    sizeof(PCNODE_DESCRIPTOR),
    SIZEOF_ARRAY(CableCaptureWaveNodes),
    CableCaptureWaveNodes,
    SIZEOF_ARRAY(CableCaptureWaveConnections),
    CableCaptureWaveConnections,
    0,
    NULL
};

#undef WVAC_CHANNELS
#undef WVAC_BITS_PER_SAMPLE
#undef WVAC_SAMPLE_RATE
#undef WVAC_BLOCK_ALIGN
#undef WVAC_AVERAGE_BYTES

#endif // _WVAC_CABLE_WAVE_TABLE_H_
