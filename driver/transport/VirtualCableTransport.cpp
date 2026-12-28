#include "VirtualCableTransport.h"

namespace
{
    NTSTATUS MapCoreStatus(wvac::core::Status status) noexcept
    {
        switch (status)
        {
        case wvac::core::Status::Ok:
            return STATUS_SUCCESS;
        case wvac::core::Status::CopyProtected:
            return STATUS_ACCESS_DENIED;
        case wvac::core::Status::InvalidArgument:
        default:
            return STATUS_INVALID_PARAMETER;
        }
    }
}
namespace wvac
{
    CableRing::CableRing() noexcept :
        m_storage(nullptr),
        m_blockReasons(0)
    {
        KeInitializeSpinLock(&m_lock);
    }

    CableRing::~CableRing()
    {
        Destroy();
    }

    NTSTATUS CableRing::Initialize(ULONG frameBytes, ULONG capacityBytes) noexcept
    {
        if (m_storage != nullptr)
        {
            return STATUS_INVALID_DEVICE_STATE;
        }
        if (frameBytes == 0 || capacityBytes == 0 || capacityBytes % frameBytes != 0)
        {
            return STATUS_INVALID_PARAMETER;
        }

        UCHAR* storage = static_cast<UCHAR*>(
            ExAllocatePool2(POOL_FLAG_NON_PAGED, capacityBytes, kPoolTag));
        if (storage == nullptr)
        {
            return STATUS_INSUFFICIENT_RESOURCES;
        }

        const core::Status status = m_core.Initialize(storage, frameBytes, capacityBytes);
        if (status != core::Status::Ok)
        {
            ExFreePoolWithTag(storage, kPoolTag);
            return MapCoreStatus(status);
        }
        m_storage = storage;
        m_blockReasons = static_cast<ULONG>(CableBlockReason::NoRenderStream);
        m_core.SetCopyProtected(true);
        return STATUS_SUCCESS;
    }

    void CableRing::Destroy() noexcept
    {
        KIRQL oldIrql;
        KeAcquireSpinLock(&m_lock, &oldIrql);
        UCHAR* storage = m_storage;
        if (storage != nullptr)
        {
            m_core.Reset();
            m_core.Detach();
            m_storage = nullptr;
            m_blockReasons = 0;
        }
        KeReleaseSpinLock(&m_lock, oldIrql);

        if (storage != nullptr)
        {
            ExFreePoolWithTag(storage, kPoolTag);
        }
    }

    NTSTATUS CableRing::Write(const UCHAR* source, ULONG byteCount) noexcept
    {
        KIRQL oldIrql;
        KeAcquireSpinLock(&m_lock, &oldIrql);
        const core::Status status = m_core.Write(source, byteCount);
        KeReleaseSpinLock(&m_lock, oldIrql);
        return MapCoreStatus(status);
    }

    NTSTATUS CableRing::Read(UCHAR* destination, ULONG byteCount) noexcept
    {
        KIRQL oldIrql;
        KeAcquireSpinLock(&m_lock, &oldIrql);
        const core::Status status = m_core.Read(destination, byteCount);
        KeReleaseSpinLock(&m_lock, oldIrql);
        return MapCoreStatus(status);
    }

    void CableRing::Reset() noexcept
    {
        KIRQL oldIrql;
        KeAcquireSpinLock(&m_lock, &oldIrql);
        // Accumulate 10 ms of render lead to absorb render/capture timer jitter.
        m_core.Reset(kSamplesPerSecond / 100);
        KeReleaseSpinLock(&m_lock, oldIrql);
    }

    void CableRing::SetBlockReason(CableBlockReason reason, BOOLEAN blocked) noexcept
    {
        KIRQL oldIrql;
        KeAcquireSpinLock(&m_lock, &oldIrql);
        const ULONG reasonValue = static_cast<ULONG>(reason);
        const ULONG oldReasons = m_blockReasons;
        if (blocked != FALSE)
        {
            m_blockReasons |= reasonValue;
        }
        else
        {
            m_blockReasons &= ~reasonValue;
        }
        if (m_blockReasons != oldReasons)
        {
            m_core.SetCopyProtected(m_blockReasons != 0);
        }
        KeReleaseSpinLock(&m_lock, oldIrql);
    }

    CableStatistics CableRing::GetStatistics() noexcept
    {
        KIRQL oldIrql;
        KeAcquireSpinLock(&m_lock, &oldIrql);
        const CableStatistics statistics = m_core.GetStatistics();
        KeReleaseSpinLock(&m_lock, oldIrql);
        return statistics;
    }

    VirtualCableTransport::VirtualCableTransport() noexcept :
        m_initialized(FALSE)
    {
    }

    NTSTATUS VirtualCableTransport::Initialize() noexcept
    {
        if (m_initialized != FALSE)
        {
            return STATUS_INVALID_DEVICE_STATE;
        }

        NTSTATUS status = m_cableA.Initialize(kFrameBytes, kCapacityBytes);
        if (!NT_SUCCESS(status))
        {
            return status;
        }

        status = m_cableB.Initialize(kFrameBytes, kCapacityBytes);
        if (!NT_SUCCESS(status))
        {
            m_cableA.Destroy();
        }
        else
        {
            m_initialized = TRUE;
        }
        return status;
    }

    void VirtualCableTransport::Destroy() noexcept
    {
        m_cableB.Destroy();
        m_cableA.Destroy();
        m_initialized = FALSE;
    }

    CableRing* VirtualCableTransport::Get(CableId cableId) noexcept
    {
        if (m_initialized == FALSE)
        {
            return nullptr;
        }
        if (cableId == CableId::A)
        {
            return &m_cableA;
        }
        if (cableId == CableId::B)
        {
            return &m_cableB;
        }
        return nullptr;
    }

    void VirtualCableTransport::SetAdapterAvailable(BOOLEAN available) noexcept
    {
        if (m_initialized == FALSE)
        {
            return;
        }

        const BOOLEAN blocked = available == FALSE ? TRUE : FALSE;
        m_cableA.SetBlockReason(CableBlockReason::AdapterUnavailable, blocked);
        m_cableB.SetBlockReason(CableBlockReason::AdapterUnavailable, blocked);
    }
}
