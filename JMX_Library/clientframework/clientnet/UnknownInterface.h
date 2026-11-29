#pragma once

// Native File: JMX_Library/NetEngine/UnknownInterface.cpp (header companion)
// RTTI Tag: IUnknownInterface (N/A No COL)

struct IUnknownInterface {
    virtual ~IUnknownInterface() = default;
    virtual int QueryInterface(int iid, void** outPtr) = 0;
};
