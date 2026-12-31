// A mouse for the invisible screen: its clicks go through the desktop to the window under the pointer, like a person's.
// (QTest hands clicks straight to a window. Menus then are no real menus: Wayland opens those only after real input.)
#pragma once
#include <QPoint>
#include <QTest>
#include <cstring>
#include <linux/input-event-codes.h>
#include <memory>
#include <wayland-client.h>
#include <wayland-fake-input-client.h>

namespace argussweep::test {

class RealPointer {
public:
    RealPointer() : m_display(wl_display_connect(nullptr))
    {
        if (!m_display)
            return;
        static constexpr wl_registry_listener kListener{
            [](void *self, wl_registry *registry, uint32_t id, const char *interface, uint32_t version) {
                if (std::strcmp(interface, org_kde_kwin_fake_input_interface.name) == 0 && version >= kVersion)
                    static_cast<RealPointer *>(self)->m_input = static_cast<org_kde_kwin_fake_input *>(wl_registry_bind(registry, id, &org_kde_kwin_fake_input_interface, kVersion));
            },
            [](void *, wl_registry *, uint32_t) {}};
        wl_registry_add_listener(wl_display_get_registry(m_display.get()), &kListener, this);
        wl_display_roundtrip(m_display.get());
        if (m_input != nullptr)
            org_kde_kwin_fake_input_authenticate(m_input, "Argussweep tests", "clicks on the invisible test screen");
    }
    // Whether the desktop lets the test move its pointer.
    [[nodiscard]] bool ready() const { return m_input != nullptr; }

    // Moves the pointer to a place of the screen and clicks there.
    void click(QPoint screen, Qt::MouseButton button = Qt::LeftButton)
    {
        if (m_input == nullptr)
            return;
        org_kde_kwin_fake_input_pointer_motion_absolute(m_input, wl_fixed_from_int(screen.x()), wl_fixed_from_int(screen.y()));
        send();
        const uint32_t code = button == Qt::RightButton ? BTN_RIGHT : BTN_LEFT;
        for (const uint32_t state : {WL_POINTER_BUTTON_STATE_PRESSED, WL_POINTER_BUTTON_STATE_RELEASED}) {
            org_kde_kwin_fake_input_button(m_input, code, state);
            send();
        }
    }

private:
    static constexpr uint32_t kVersion = 3;  // the first with absolute positions
    struct Closer {
        void operator()(wl_display *display) const { wl_display_disconnect(display); }
    };
    // Hands everything to the desktop, and gives the app time to react.
    void send()
    {
        wl_display_roundtrip(m_display.get());
        QTest::qWait(60);
    }
    std::unique_ptr<wl_display, Closer> m_display;
    org_kde_kwin_fake_input *m_input = nullptr;
};

}  // namespace argussweep::test
