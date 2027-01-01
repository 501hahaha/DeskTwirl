// Modified by the Windows fork, 2026-12-31 to 2027-01-01. See NOTICE.md.
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2015 - 2016 Symless Ltd.
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "deskflow/ClipboardChunk.h"

#include "base/Log.h"
#include "base/String.h"
#include "deskflow/ProtocolTypes.h"
#include "deskflow/ProtocolUtil.h"
#include "io/IStream.h"
#include <cstring>
#include <charconv>
#include "deskflow/IClipboard.h"


ClipboardChunk::ClipboardChunk(size_t size) : Chunk(size)
{
  m_dataSize = size - CLIPBOARD_CHUNK_META_SIZE;
}

ClipboardChunk *ClipboardChunk::start(ClipboardID id, uint32_t sequence, const std::string &size)
{
  size_t sizeLength = size.size();
  ClipboardChunk *start = new ClipboardChunk(sizeLength + CLIPBOARD_CHUNK_META_SIZE);
  char *chunk = start->m_chunk;

  chunk[0] = id;
  std::memcpy(&chunk[1], &sequence, 4);
  chunk[5] = kDataStart;
  memcpy(&chunk[6], size.c_str(), sizeLength);
  chunk[sizeLength + CLIPBOARD_CHUNK_META_SIZE - 1] = '\0';

  return start;
}

ClipboardChunk *ClipboardChunk::data(ClipboardID id, uint32_t sequence, const std::string &data)
{
  size_t dataSize = data.size();
  ClipboardChunk *chunk = new ClipboardChunk(dataSize + CLIPBOARD_CHUNK_META_SIZE);
  char *chunkData = chunk->m_chunk;

  chunkData[0] = id;
  std::memcpy(&chunkData[1], &sequence, 4);
  chunkData[5] = kDataChunk;
  memcpy(&chunkData[6], data.c_str(), dataSize);
  chunkData[dataSize + CLIPBOARD_CHUNK_META_SIZE - 1] = '\0';

  return chunk;
}

ClipboardChunk *ClipboardChunk::end(ClipboardID id, uint32_t sequence)
{
  ClipboardChunk *end = new ClipboardChunk(CLIPBOARD_CHUNK_META_SIZE);
  char *chunk = end->m_chunk;

  chunk[0] = id;
  std::memcpy(&chunk[1], &sequence, 4);
  chunk[5] = kDataEnd;
  chunk[CLIPBOARD_CHUNK_META_SIZE - 1] = '\0';

  return end;
}

void ClipboardChunk::Receiver::reset()
{
  m_id = kClipboardEnd;
  m_sequence = 0;
  m_expected = 0;
  std::string().swap(m_data);
}

int ClipboardChunk::Receiver::read(deskflow::IStream *stream, ClipboardID &id, uint32_t &sequence, size_t limit)
{
  uint8_t mark;
  std::string data;
  if (!ProtocolUtil::readf(stream, kMsgDClipboard + 4, &id, &sequence, &mark, &data)) {
    reset();
    return kError;
  }
  return append(id, sequence, mark, data, limit);
}

int ClipboardChunk::Receiver::append(ClipboardID id, uint32_t sequence, uint8_t mark,
                                     const std::string &data, size_t limit)
{
  auto reject = [this] { reset(); return kError; };
  if (id >= kClipboardEnd || limit == 0)
    return reject();
  if (mark == kDataStart) {
    reset();
    const auto *end = data.data() + data.size();
    const auto result = std::from_chars(data.data(), end, m_expected);
    if (result.ec != std::errc{} || result.ptr != end || m_expected < 4 || m_expected > limit)
      return reject();
    m_id = id;
    m_sequence = sequence;
    return kStart;
  }
  if (id != m_id || sequence != m_sequence || m_expected > limit)
    return reject();
  if (mark == kDataChunk) {
    if (data.size() > m_expected - m_data.size())
      return reject();
    m_data.append(data);
    return kNotFinish;
  }
  if (mark != kDataEnd || !data.empty() || m_data.size() != m_expected || !IClipboard::validPayload(m_data))
    return reject();
  m_id = kClipboardEnd;
  return kFinish;
}

void ClipboardChunk::send(deskflow::IStream *stream, void *data)
{
  ClipboardChunk *clipboardData = static_cast<ClipboardChunk *>(data);

  LOG((CLOG_DEBUG1 "sending clipboard chunk"));

  char *chunk = clipboardData->m_chunk;
  ClipboardID id = chunk[0];
  uint32_t sequence;
  std::memcpy(&sequence, &chunk[1], 4);
  uint8_t mark = chunk[5];
  std::string dataChunk(&chunk[6], clipboardData->m_dataSize);

  switch (mark) {
  case kDataStart:
    LOG((CLOG_DEBUG2 "sending clipboard chunk start: size=%s", dataChunk.c_str()));
    break;

  case kDataChunk:
    LOG((CLOG_DEBUG2 "sending clipboard chunk data: size=%i", dataChunk.size()));
    break;

  case kDataEnd:
    LOG((CLOG_DEBUG2 "sending clipboard finished"));
    break;
  }

  ProtocolUtil::writef(stream, kMsgDClipboard, id, sequence, mark, &dataChunk);
}
