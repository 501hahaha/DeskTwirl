// Modified by the Windows fork, 2026-12-31 to 2027-01-01. See NOTICE.md.
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2012 - 2016 Symless Ltd.
 * SPDX-FileCopyrightText: (C) 2004 Chris Schoeneman
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "deskflow/IClipboard.h"

#include <vector>

//
// IClipboard
//

void IClipboard::unmarshall(IClipboard *clipboard, const std::string &data, Time time)
{
  assert(clipboard != NULL);

  // Validate every length before changing the existing clipboard. Unknown
  // formats are skipped without converting their IDs to the local enum.
  if (!clipboard || !validPayload(data) || !clipboard->open(time))
    return;
  const auto *cursor = data.data() + 4;
  const uint32_t count = readUInt32(data.data());
  clipboard->empty();
  for (uint32_t i = 0; i < count; ++i) {
    const auto format = readUInt32(cursor);
    const auto length = readUInt32(cursor + 4);
    cursor += 8;
    if (format < static_cast<uint32_t>(kNumFormats))
      clipboard->add(static_cast<EFormat>(format), std::string(cursor, length));
    cursor += length;
  }
  clipboard->close();
}

bool IClipboard::validPayload(const std::string &data)
{
  if (data.size() < 4)
    return false;
  const auto count = readUInt32(data.data());
  size_t offset = 4;
  if (count > (data.size() - offset) / 8)
    return false;
  for (uint32_t i = 0; i < count; ++i) {
    if (data.size() - offset < 8)
      return false;
    const auto length = readUInt32(data.data() + offset + 4);
    offset += 8;
    if (length > data.size() - offset)
      return false;
    offset += length;
  }
  return offset == data.size();
}

std::string IClipboard::marshall(const IClipboard *clipboard)
{
  // return data format:
  // 4 bytes => number of formats included
  // 4 bytes => format enum
  // 4 bytes => clipboard data size n
  // n bytes => clipboard data
  // back to the second 4 bytes if there is another format

  assert(clipboard != NULL);

  std::string data;

  std::vector<std::string> formatData;
  formatData.resize(IClipboard::kNumFormats);
  // FIXME -- use current time
  if (clipboard->open(0)) {

    // compute size of marshalled data
    uint32_t size = 4;
    uint32_t numFormats = 0;
    for (uint32_t format = 0; format != IClipboard::kNumFormats; ++format) {
      if (clipboard->has(static_cast<IClipboard::EFormat>(format))) {
        ++numFormats;
        formatData[format] = clipboard->get(static_cast<IClipboard::EFormat>(format));
        size += 4 + 4 + (uint32_t)formatData[format].size();
      }
    }

    // allocate space
    data.reserve(size);

    // marshall the data
    writeUInt32(&data, numFormats);
    for (uint32_t format = 0; format != IClipboard::kNumFormats; ++format) {
      if (clipboard->has(static_cast<IClipboard::EFormat>(format))) {
        writeUInt32(&data, format);
        writeUInt32(&data, (uint32_t)formatData[format].size());
        data += formatData[format];
      }
    }
    clipboard->close();
  }

  return data;
}

bool IClipboard::copy(IClipboard *dst, const IClipboard *src)
{
  assert(dst != NULL);
  assert(src != NULL);

  return copy(dst, src, src->getTime());
}

bool IClipboard::copy(IClipboard *dst, const IClipboard *src, Time time)
{
  assert(dst != NULL);
  assert(src != NULL);

  bool success = false;
  if (src->open(time)) {
    if (dst->open(time)) {
      if (dst->empty()) {
        for (int32_t format = 0; format != IClipboard::kNumFormats; ++format) {
          IClipboard::EFormat eFormat = (IClipboard::EFormat)format;
          if (src->has(eFormat)) {
            dst->add(eFormat, src->get(eFormat));
          }
        }
        success = true;
      }
      dst->close();
    }
    src->close();
  }

  return success;
}

uint32_t IClipboard::readUInt32(const char *buf)
{
  const unsigned char *ubuf = reinterpret_cast<const unsigned char *>(buf);
  return (static_cast<uint32_t>(ubuf[0]) << 24) | (static_cast<uint32_t>(ubuf[1]) << 16) |
         (static_cast<uint32_t>(ubuf[2]) << 8) | static_cast<uint32_t>(ubuf[3]);
}

void IClipboard::writeUInt32(std::string *buf, uint32_t v)
{
  *buf += static_cast<uint8_t>((v >> 24) & 0xff);
  *buf += static_cast<uint8_t>((v >> 16) & 0xff);
  *buf += static_cast<uint8_t>((v >> 8) & 0xff);
  *buf += static_cast<uint8_t>(v & 0xff);
}
