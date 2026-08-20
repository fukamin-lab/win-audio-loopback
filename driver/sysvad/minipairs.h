/*++

Copyright (c) 2026 Fukamin Lab

Module Name:

    minipairs.h

Abstract:

    Four endpoint pairs for two independent virtual audio cables.

--*/

#ifndef _WVAC_MINIPAIRS_H_
#define _WVAC_MINIPAIRS_H_

#include "cabletoptable.h"
#include "cablewavetable.h"

NTSTATUS
CreateMiniportWaveRTSYSVAD
(
    _Out_       PUNKNOWN *,
    _In_        REFCLSID,
    _In_opt_    PUNKNOWN,
    _In_        POOL_FLAGS,
    _In_        PUNKNOWN,
    _In_opt_    PVOID,
    _In_        PENDPOINT_MINIPAIR
);

NTSTATUS
CreateMiniportTopologySYSVAD
(
    _Out_       PUNKNOWN *,
    _In_        REFCLSID,
    _In_opt_    PUNKNOWN,
    _In_        POOL_FLAGS,
    _In_        PUNKNOWN,
    _In_opt_    PVOID,
    _In_        PENDPOINT_MINIPAIR
);

static struct
{
    KSAUDIO_PACKETSIZE_CONSTRAINTS2 TransportPacketConstraints;
    KSAUDIO_PACKETSIZE_PROCESSINGMODE_CONSTRAINT AdditionalProcessingConstraints[2];
} CableWaveRtPacketSizeConstraints =
{
    {
        2 * HNSTIME_PER_MILLISECOND,
        FILE_LONG_ALIGNMENT,
        0,
        3,
        {
            STATIC_AUDIO_SIGNALPROCESSINGMODE_DEFAULT,
            0,
            2 * HNSTIME_PER_MILLISECOND,
        },
    },
    {
        {
            STATIC_AUDIO_SIGNALPROCESSINGMODE_RAW,
            0,
            2 * HNSTIME_PER_MILLISECOND,
        },
        {
            STATIC_AUDIO_SIGNALPROCESSINGMODE_COMMUNICATIONS,
            0,
            2 * HNSTIME_PER_MILLISECOND,
        },
    },
};

static const SYSVAD_DEVPROPERTY CableWaveFilterInterfaceProperties[] =
{
    {
        &DEVPKEY_KsAudio_PacketSize_Constraints2,
        DEVPROP_TYPE_BINARY,
        sizeof(CableWaveRtPacketSizeConstraints),
        &CableWaveRtPacketSizeConstraints,
    },
};

#define DECLARE_CABLE_PLAYBACK_PAIR(                                               \
    Prefix, DeviceTypeValue, CableValue, TopologyNameValue, WaveNameValue)         \
static PHYSICALCONNECTIONTABLE Prefix##PhysicalConnections[] =                    \
{                                                                                 \
    { KSPIN_TOPO_WAVEOUT_SOURCE, KSPIN_WAVE_RENDER3_SOURCE,                       \
      CONNECTIONTYPE_WAVE_OUTPUT },                                               \
};                                                                                \
static ENDPOINT_MINIPAIR Prefix##Miniports =                                      \
{                                                                                 \
    DeviceTypeValue,                                                              \
    TopologyNameValue, NULL,                                                       \
    CreateMiniportTopologySYSVAD,                                                 \
    &Prefix##TopoFilterDescriptor,                                                \
    0, NULL,                                                                      \
    WaveNameValue, NULL,                                                           \
    CreateMiniportWaveRTSYSVAD,                                                   \
    &CableRenderWaveFilterDescriptor,                                             \
    SIZEOF_ARRAY(CableWaveFilterInterfaceProperties),                             \
    CableWaveFilterInterfaceProperties,                                           \
    2,                                                                            \
    Prefix##FormatsAndModes,                                                      \
    SIZEOF_ARRAY(Prefix##FormatsAndModes),                                         \
    Prefix##PhysicalConnections,                                                  \
    SIZEOF_ARRAY(Prefix##PhysicalConnections),                                    \
    ENDPOINT_NO_FLAGS,                                                            \
    NULL, 0, NULL,                                                                \
    CableValue,                                                                   \
    CableEndpointPlayback,                                                        \
}

#define DECLARE_CABLE_RECORDING_PAIR(                                              \
    Prefix, DeviceTypeValue, CableValue, TopologyNameValue, WaveNameValue)         \
static PHYSICALCONNECTIONTABLE Prefix##PhysicalConnections[] =                    \
{                                                                                 \
    { KSPIN_TOPO_BRIDGE, KSPIN_WAVE_BRIDGE, CONNECTIONTYPE_TOPOLOGY_OUTPUT },     \
};                                                                                \
static ENDPOINT_MINIPAIR Prefix##Miniports =                                      \
{                                                                                 \
    DeviceTypeValue,                                                              \
    TopologyNameValue, NULL,                                                       \
    CreateMiniportTopologySYSVAD,                                                 \
    &Prefix##TopoFilterDescriptor,                                                \
    0, NULL,                                                                      \
    WaveNameValue, NULL,                                                           \
    CreateMiniportWaveRTSYSVAD,                                                   \
    &CableCaptureWaveFilterDescriptor,                                            \
    SIZEOF_ARRAY(CableWaveFilterInterfaceProperties),                             \
    CableWaveFilterInterfaceProperties,                                           \
    2,                                                                            \
    Prefix##FormatsAndModes,                                                      \
    SIZEOF_ARRAY(Prefix##FormatsAndModes),                                         \
    Prefix##PhysicalConnections,                                                  \
    SIZEOF_ARRAY(Prefix##PhysicalConnections),                                    \
    ENDPOINT_NO_FLAGS,                                                            \
    NULL, 0, NULL,                                                                \
    CableValue,                                                                   \
    CableEndpointRecording,                                                       \
}

DECLARE_CABLE_PLAYBACK_PAIR(
    CableAPlayback,
    eCableAPlaybackDevice,
    wvac::CableId::A,
    L"TopologyCableAPlayback",
    L"WaveCableAPlayback");
DECLARE_CABLE_RECORDING_PAIR(
    CableARecording,
    eCableARecordingDevice,
    wvac::CableId::A,
    L"TopologyCableARecording",
    L"WaveCableARecording");
DECLARE_CABLE_PLAYBACK_PAIR(
    CableBPlayback,
    eCableBPlaybackDevice,
    wvac::CableId::B,
    L"TopologyCableBPlayback",
    L"WaveCableBPlayback");
DECLARE_CABLE_RECORDING_PAIR(
    CableBRecording,
    eCableBRecordingDevice,
    wvac::CableId::B,
    L"TopologyCableBRecording",
    L"WaveCableBRecording");

#undef DECLARE_CABLE_PLAYBACK_PAIR
#undef DECLARE_CABLE_RECORDING_PAIR

static PENDPOINT_MINIPAIR g_RenderEndpoints[] =
{
    &CableAPlaybackMiniports,
    &CableBPlaybackMiniports,
};

#define g_cRenderEndpoints (SIZEOF_ARRAY(g_RenderEndpoints))

static PENDPOINT_MINIPAIR g_CaptureEndpoints[] =
{
    &CableARecordingMiniports,
    &CableBRecordingMiniports,
};

#define g_cCaptureEndpoints (SIZEOF_ARRAY(g_CaptureEndpoints))
#define g_MaxMiniports ((g_cRenderEndpoints + g_cCaptureEndpoints) * 2)

#endif // _WVAC_MINIPAIRS_H_
