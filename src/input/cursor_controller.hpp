#pragma once

namespace ls {

class CursorController {
public:
    CursorController() = default;
    ~CursorController();

    void apply(bool hideCursor, bool clipCursor, int rx, int ry, int rw, int rh);
    void restore();

private:
    bool m_hidden = false;
    bool m_clipped = false;
};

} // namespace ls
