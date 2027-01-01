// Modified by the Windows fork, 2026-12-31 to 2027-01-01. See NOTICE.md.
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2015 - 2016 Symless Ltd.
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "common/Common.h"
#include "deskflow/Chunk.h"
#include "deskflow/ClipboardTypes.h"

#include <string>

#define CLIPBOARD_CHUNK_META_SIZE 7

namespace deskflow {
class IStream;
};

class ClipboardChunk : public Chunk
{
public:
  ClipboardChunk(size_t size);

  static ClipboardChunk *start(ClipboardID id, uint32_t sequence, const std::string &size);
  static ClipboardChunk *data(ClipboardID id, uint32_t sequence, const std::string &data);
  static ClipboardChunk *end(ClipboardID id, uint32_t sequence);

  static void send(deskflow::IStream *stream, void *data);

  // One receiver per connection; never share a size or payload across peers.
  class Receiver {
  public:
    int read(deskflow::IStream *stream, ClipboardID &id, uint32_t &sequence, size_t limit);
    int append(ClipboardID id, uint32_t sequence, uint8_t mark, const std::string &data, size_t limit);
    const std::string &payload() const { return m_data; }
    void reset();

  private:
    std::string m_data;
    size_t m_expected = 0;
    ClipboardID m_id = kClipboardEnd;
    uint32_t m_sequence = 0;
  };
};
