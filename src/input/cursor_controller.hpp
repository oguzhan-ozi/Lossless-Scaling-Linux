#pragma once

namespace ls {

class CursorController {
public:
    CursorController() = default;
    ~CursorController();

    void hide();
    void restore();

private:
    void* m_display = nullptr; // Display*; the X server shows the cursor again once this connection closes
};

} // namespace ls
