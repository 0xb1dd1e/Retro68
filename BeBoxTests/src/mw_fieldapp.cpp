/*
 * Experimental emulator test adapted from memsom/beos-powerpc-compiler
 * a5ba158db15b73e5fc1ffeb417ba431e74f59cac, tests/native/fieldapp.cpp.
 * Synthetic input exercises translated virtual dispatch without requiring
 * an interactive emulator window.
 */
#include <Application.h>
#include <Message.h>
#include <MessageRunner.h>
#include <View.h>
#include <Window.h>
#include <stdio.h>

class FieldView : public BView {
public:
    FieldView(BRect frame)
        : BView(frame, "fieldview", B_FOLLOW_ALL, B_WILL_DRAW),
          draws(0), mouse(0), keys(0), point(0, 0), key(0) { }

    void Draw(BRect update) override { ++draws; StrokeRect(update); }
    void MouseDown(BPoint where) override { ++mouse; point = where; }
    void KeyDown(const char *bytes, int32 count) override
    {
        ++keys;
        if (bytes && count > 0) key = bytes[0];
    }
    void MessageReceived(BMessage *message) override
    {
        if (message->what == 'go') {
            KeyDown("y", 1);
        } else if (message->what == 'repo') {
            printf("fieldapp draws=%d mouse=%d keys=%d point=%.0f,%.0f key=%c\n",
                   draws, mouse, keys, point.x, point.y, key ? key : '?');
            be_app->PostMessage(B_QUIT_REQUESTED);
        } else {
            BView::MessageReceived(message);
        }
    }

private:
    int draws, mouse, keys;
    BPoint point;
    char key;
};

class FieldWindow : public BWindow {
public:
    FieldWindow() : BWindow(BRect(50, 50, 320, 220), "fieldapp",
                            B_TITLED_WINDOW, 0) { }
    bool QuitRequested() override { return true; }
};

class FieldApplication : public BApplication {
public:
    FieldApplication() : BApplication("application/x-retro68-fieldapp") { }
    void ReadyToRun() override
    {
        FieldWindow *window = new FieldWindow;
        FieldView *view = new FieldView(window->Bounds());
        window->AddChild(view);
        window->Show();

        BMessage mouse(B_MOUSE_DOWN);
        mouse.AddPoint("be:view_where", BPoint(12, 34));
        mouse.AddInt32("buttons", B_PRIMARY_MOUSE_BUTTON);
        window->PostMessage(&mouse, view);

        BMessage key('go'), report('repo');
        new BMessageRunner(view, &key, 600000ULL, 1);
        new BMessageRunner(view, &report, 2000000ULL, 1);
    }
};

int main()
{
    FieldApplication application;
    application.Run();
    return 0;
}
