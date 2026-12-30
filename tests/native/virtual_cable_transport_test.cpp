#include <thread>
#include <vector>

#include "../../driver/transport/VirtualCableTransport.h"

namespace
{
    bool Equal(const UCHAR* left, const UCHAR* right, size_t count)
    {
        for (size_t index = 0; index < count; ++index)
        {
            if (left[index] != right[index])
            {
                return false;
            }
        }
        return true;
    }
}

int main()
{
    using namespace wvac;

    VirtualCableTransport transport;
    if (transport.Get(CableId::A) != nullptr ||
        transport.Initialize() != STATUS_SUCCESS)
    {
        return 1;
    }

    CableRing* const cableA = transport.Get(CableId::A);
    CableRing* const cableB = transport.Get(CableId::B);
    if (cableA == nullptr || cableB == nullptr || cableA == cableB ||
        transport.Get(static_cast<CableId>(2)) != nullptr)
    {
        return 2;
    }

    const UCHAR frameA[] = {1, 2, 3, 4};
    const UCHAR frameB[] = {5, 6, 7, 8};
    if (cableA->Write(frameA, sizeof(frameA)) != STATUS_ACCESS_DENIED ||
        cableB->Write(frameB, sizeof(frameB)) != STATUS_ACCESS_DENIED)
    {
        return 3;
    }

    cableA->SetBlockReason(CableBlockReason::NoRenderStream, FALSE);
    cableB->SetBlockReason(CableBlockReason::NoRenderStream, FALSE);
    if (cableA->Write(frameA, 2) != STATUS_INVALID_PARAMETER ||
        cableA->Write(frameA, sizeof(frameA)) != STATUS_SUCCESS ||
        cableB->Write(frameB, sizeof(frameB)) != STATUS_SUCCESS)
    {
        return 4;
    }

    UCHAR outputA[4]{};
    UCHAR outputB[4]{};
    if (cableA->Read(outputA, sizeof(outputA)) != STATUS_SUCCESS ||
        cableB->Read(outputB, sizeof(outputB)) != STATUS_SUCCESS ||
        !Equal(outputA, frameA, sizeof(frameA)) ||
        !Equal(outputB, frameB, sizeof(frameB)))
    {
        return 5;
    }

    constexpr ULONG all = static_cast<ULONG>(-1);
    constexpr long db = 65536;
    const UCHAR full[] = { 0xff, 0x7f, 0x00, 0x80 };
    auto capture = [&]() {
        return cableA->Write(full, sizeof(full)) == STATUS_SUCCESS &&
               cableA->Read(outputA, sizeof(outputA)) == STATUS_SUCCESS;
    };
    if (cableA->RecordingControl(false, 0) || cableB->RecordingControl(false, 1) ||
        !capture() || !Equal(outputA, full, 4)) return 12;
    cableA->SetRecordingControl(false, all, -6 * db);
    cableA->SetRecordingControl(true, 1, 1);
    const UCHAR reduced[] = { 0x26, 0x40, 0, 0 }; // round(32767 * 10^-0.3)
    if (!capture() || !Equal(outputA, reduced, 4) ||
        cableA->RecordingControl(false, 1) != -6 * db ||
        cableB->RecordingControl(false, 0) || cableB->RecordingControl(true, 1)) return 13;
    cableA->SetRecordingControl(false, all, 30 * db);
    cableA->SetRecordingControl(true, all, 0);
    if (cableA->RecordingControl(false, 0) || cableA->RecordingControl(false, 1) ||
        !capture() || !Equal(outputA, full, 4)) return 14;
    cableA->SetRecordingControl(false, 0, -2147483647L - 1);
    if (cableA->RecordingControl(false, 0) != -96 * db) return 15;
    for (long level = -96 * db; level <= 0; level += kCaptureStep)
    {
        cableA->SetRecordingControl(false, all, level);
        if (cableA->RecordingControl(false, 0) != level ||
            cableA->RecordingControl(false, 1) != level || !capture()) return 16;
    }

    cableA->SetBlockReason(CableBlockReason::ContentProtection, TRUE);
    cableA->SetBlockReason(CableBlockReason::AdapterUnavailable, TRUE);
    cableA->SetBlockReason(CableBlockReason::ContentProtection, FALSE);
    if (cableA->Write(frameA, sizeof(frameA)) != STATUS_ACCESS_DENIED)
    {
        return 6;
    }
    cableA->SetBlockReason(CableBlockReason::AdapterUnavailable, FALSE);

    constexpr size_t threadCount = 4;
    constexpr size_t writesPerThread = 1000;
    const auto beforeA = cableA->GetStatistics();
    const auto beforeB = cableB->GetStatistics();
    std::vector<std::thread> workers;
    for (size_t index = 0; index < threadCount; ++index)
    {
        workers.emplace_back([=]() {
            for (size_t write = 0; write < writesPerThread; ++write)
            {
                (void)cableA->Write(frameA, sizeof(frameA));
                (void)cableB->Write(frameB, sizeof(frameB));
            }
        });
    }
    for (auto& worker : workers)
    {
        worker.join();
    }

    const auto afterA = cableA->GetStatistics();
    const auto afterB = cableB->GetStatistics();
    const auto expectedBytes = threadCount * writesPerThread * sizeof(frameA);
    if (afterA.BytesAccepted - beforeA.BytesAccepted != expectedBytes ||
        afterB.BytesAccepted - beforeB.BytesAccepted != expectedBytes ||
        afterA.CapacityBytes != kCapacityBytes ||
        afterB.CapacityBytes != kCapacityBytes)
    {
        return 7;
    }

    transport.SetAdapterAvailable(FALSE);
    if (cableA->Write(frameA, sizeof(frameA)) != STATUS_ACCESS_DENIED ||
        cableB->Write(frameB, sizeof(frameB)) != STATUS_ACCESS_DENIED)
    {
        return 8;
    }
    transport.SetAdapterAvailable(TRUE);

    // An empty capture before the first write must not consume the lead.
    constexpr ULONG halfLead = 240 * kFrameBytes;
    const UCHAR silence[halfLead]{};
    UCHAR block[halfLead + kFrameBytes];
    const auto baseline = cableA->GetStatistics();
    cableA->Reset();
    if (cableA->Read(block, halfLead) != STATUS_SUCCESS ||
        !Equal(block, silence, halfLead) ||
        cableA->Write(frameA, sizeof(frameA)) != STATUS_SUCCESS ||
        cableA->Read(block, halfLead) != STATUS_SUCCESS ||
        !Equal(block, silence, halfLead) ||
        cableA->GetStatistics().AvailableBytes != sizeof(frameA) ||
        cableA->Read(block, sizeof(block)) != STATUS_SUCCESS ||
        !Equal(block, silence, halfLead) ||
        !Equal(block + halfLead, frameA, sizeof(frameA)))
    {
        return 10;
    }
    const auto primed = cableA->GetStatistics();
    if (primed.SilenceBytes - baseline.SilenceBytes != 3 * halfLead ||
        primed.BytesReadFromCable - baseline.BytesReadFromCable != sizeof(frameA) ||
        cableA->Write(frameB, sizeof(frameB)) != STATUS_SUCCESS ||
        cableA->Read(outputA, sizeof(outputA)) != STATUS_SUCCESS ||
        !Equal(outputA, frameB, sizeof(frameB)))
    {
        return 11;
    }

    transport.Destroy();
    if (transport.Get(CableId::A) != nullptr ||
        transport.Get(CableId::B) != nullptr)
    {
        return 9;
    }
    return 0;
}
