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
        m_storage(nullptr)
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

        BYTE* storage = static_cast<BYTE*>(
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
        return STATUS_SUCCESS;
    }

    void CableRing::Destroy() noexcept
    {
        KIRQL oldIrql;
        KeAcquireSpinLock(&m_lock, &oldIrql);
        BYTE* storage = m_storage;
        if (storage != nullptr)
        {
            m_core.Reset();
            m_core.Detach();
            m_storage = nullptr;
        }
        KeReleaseSpinLock(&m_lock, oldIrql);

        if (storage != nullptr)
        {
            ExFreePoolWithTag(storage, kPoolTag);
        }
    }

    NTSTATUS CableRing::Write(const BYTE* source, ULONG byteCount) noexcept
    {
        KIRQL oldIrql;
        KeAcquireSpinLock(&m_lock, &oldIrql);
        const core::Status status = m_core.Write(source, byteCount);
        KeReleaseSpinLock(&m_lock, oldIrql);
        return MapCoreStatus(status);
    }

    NTSTATUS CableRing::Read(BYTE* destination, ULONG byteCount) noexcept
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
        m_core.Reset();
        KeReleaseSpinLock(&m_lock, oldIrql);
    }

    void CableRing::SetCopyProtected(BOOLEAN copyProtected) noexcept
    {
        KIRQL oldIrql;
        KeAcquireSpinLock(&m_lock, &oldIrql);
        m_core.SetCopyProtected(copyProtected != FALSE);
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

    NTSTATUS VirtualCableTransport::Initialize() noexcept
    {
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
        return status;
    }

    void VirtualCableTransport::Destroy() noexcept
    {
        m_cableB.Destroy();
        m_cableA.Destroy();
    }

    CableRing* VirtualCableTransport::Get(CableId cableId) noexcept
    {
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
}
