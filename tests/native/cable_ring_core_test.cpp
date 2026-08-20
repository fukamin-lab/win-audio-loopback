#include "../../shared/CableRingCore.h"

namespace
{
    bool Equal(const wvac::core::Byte* left, const wvac::core::Byte* right, size_t count)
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
    using namespace wvac::core;

    Byte storageA[16]{};
    Byte storageB[16]{};
    CableRingCore cableA;
    CableRingCore cableB;
    if (cableA.Initialize(storageA, 4, sizeof(storageA)) != Status::Ok ||
        cableB.Initialize(storageB, 4, sizeof(storageB)) != Status::Ok)
    {
        return 1;
    }

    const Byte aFirst[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
    const Byte aSecond[] = {12, 13, 14, 15, 16, 17, 18, 19};
    const Byte bInput[] = {31, 32, 33, 34};
    if (cableA.Write(aFirst, sizeof(aFirst)) != Status::Ok ||
        cableA.Write(aSecond, sizeof(aSecond)) != Status::Ok ||
        cableB.Write(bInput, sizeof(bInput)) != Status::Ok)
    {
        return 2;
    }

    Byte aOutput[16]{};
    Byte bOutput[8]{};
    const Byte expectedA[] = {4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19};
    const Byte expectedB[] = {31, 32, 33, 34, 0, 0, 0, 0};
    if (cableA.Read(aOutput, sizeof(aOutput)) != Status::Ok ||
        cableB.Read(bOutput, sizeof(bOutput)) != Status::Ok ||
        !Equal(aOutput, expectedA, sizeof(expectedA)) ||
        !Equal(bOutput, expectedB, sizeof(expectedB)))
    {
        return 3;
    }

    cableA.SetCopyProtected(true);
    if (cableA.Write(bInput, sizeof(bInput)) != Status::CopyProtected)
    {
        return 4;
    }
    Byte protectedOutput[4] = {1, 1, 1, 1};
    if (cableA.Read(protectedOutput, sizeof(protectedOutput)) != Status::Ok)
    {
        return 5;
    }
    const Byte silence[4]{};
    if (!Equal(protectedOutput, silence, sizeof(silence)))
    {
        return 6;
    }

    const Statistics a = cableA.GetStatistics();
    const Statistics b = cableB.GetStatistics();
    if (!a.CopyProtected || b.CopyProtected || a.Generation == b.Generation ||
        a.ProtectedDropBytes != sizeof(bInput) || b.ProtectedDropBytes != 0)
    {
        return 7;
    }

    cableA.SetCopyProtected(false);
    if (cableA.Write(bInput, sizeof(bInput)) != Status::Ok)
    {
        return 8;
    }
    Byte unprotectedOutput[4]{};
    if (cableA.Read(unprotectedOutput, sizeof(unprotectedOutput)) != Status::Ok ||
        !Equal(unprotectedOutput, bInput, sizeof(bInput)))
    {
        return 9;
    }

    const Counter generationBeforeReset = cableA.GetStatistics().Generation;
    cableA.Reset();
    Byte resetOutput[4] = {1, 1, 1, 1};
    if (cableA.Read(resetOutput, sizeof(resetOutput)) != Status::Ok ||
        !Equal(resetOutput, silence, sizeof(silence)) ||
        cableA.GetStatistics().Generation != generationBeforeReset + 1)
    {
        return 10;
    }

    if (cableA.Write(bInput, 2) != Status::InvalidArgument ||
        cableA.Read(resetOutput, 2) != Status::InvalidArgument ||
        cableA.Write(bInput, 0) != Status::Ok)
    {
        return 11;
    }

    const Byte oversizedInput[] = {
        0, 1, 2, 3, 4, 5, 6, 7, 8, 9,
        10, 11, 12, 13, 14, 15, 16, 17, 18, 19,
    };
    const Byte newestFrames[] = {
        4, 5, 6, 7, 8, 9, 10, 11,
        12, 13, 14, 15, 16, 17, 18, 19,
    };
    Byte oversizedOutput[16]{};
    if (cableA.Write(oversizedInput, sizeof(oversizedInput)) != Status::Ok ||
        cableA.Read(oversizedOutput, sizeof(oversizedOutput)) != Status::Ok ||
        !Equal(oversizedOutput, newestFrames, sizeof(newestFrames)))
    {
        return 12;
    }
    return 0;
}
