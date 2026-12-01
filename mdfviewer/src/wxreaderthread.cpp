/*
 * Copyright 2026 Ingemar Hedvall
 * SPDX-License-Identifier: MIT
 */

#include "wxreaderthread.h"

#include "mdfdocument.h"


namespace mdf::viewer {
WxReaderThread::WxReaderThread(MdfDocument* document)
  : document_(document) {
}

WxReaderThread::~WxReaderThread() {
  StopThread();
}

/**
 * @brief Generate an event onto the main event queue..
 *
 * Generates an event on the main thread that notifies other objects of a
 * sample update. The event is added onto the docuemnt event queue.
 */
void WxReaderThread::FireValueUpdateEvent() {
  if (document_ == nullptr) {
    return;
  }

  auto* event = new wxCommandEvent(SAMPLE_UPDATE_EVENT);
  document_->QueueEvent(event);
}
} // mdf::viewer