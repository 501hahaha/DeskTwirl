// SPDX-FileCopyrightText: 2027 DeskTwirl contributors
// SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
#pragma once

#include <cstdint>
#include <optional>

// Owned by the input event loop, not by an individual Windows desktop.
// A desktop becoming inaccessible must not change which PC owns the cursor.
class MSWindowsCursorState
{
public:
  explicit MSWindowsCursorState(bool primary) : m_primary(primary), m_entered(primary) {}

  template<class CursorProbe> static bool canLeave(bool primary, CursorProbe probe)
  {
    // A secondary receives CLeave after the host has already switched away.
    // Only the primary can veto leaving before it hands over the pointer.
    return !primary || probe();
  }

  void enter() { m_entered = true; }
  void leave() { m_entered = false; invalidate(); }
  void reset() { m_entered = m_primary; invalidate(); }
  bool entered() const { return m_entered; }

  void remember(int32_t x, int32_t y)
  {
    // Client::enter sends the first absolute move before Screen::enter.
    if (!m_primary)
      m_last = Position{x, y};
  }
  void invalidate() { m_last.reset(); }

  struct Position { int32_t x, y; };

  Position fallback(int32_t left, int32_t top, int32_t width, int32_t height, Position center) const
  {
    if (m_entered && m_last && m_last->x >= left && m_last->y >= top &&
        int64_t(m_last->x) - left < width && int64_t(m_last->y) - top < height)
      return *m_last;
    return center;
  }

private:
  bool m_primary;
  bool m_entered;
  std::optional<Position> m_last;
};
