/*
* Copyright 2026 Ingemar Hedvall
 * SPDX-License-Identifier: MIT
 */


#pragma once
#include <wx/event.h>

#include "mdf/readerthread.h"



namespace mdf::viewer {
class MdfDocument;

class WxReaderThread : public ReaderThread {
public:
  WxReaderThread() = delete;
  WxReaderThread(MdfDocument* document);
  ~WxReaderThread() override;
protected:
  void FireValueUpdateEvent() override;
private:
  MdfDocument* document_ = nullptr;
};

}  // namespace mdf::viewer


