#pragma once
// A plugin that freezes or crashes the application while it is opened must not do it every time: a song
// that holds one could never be opened again. What is being opened is written down; when the
// application stopped meanwhile, that plugin stays closed the next time, until the user wants it back.
#include <QString>

namespace halfstar::guard {

// At the start of the application: was one being opened when it stopped?
void begin();
bool isHeld(const QString& path);       // left closed, unless its file has changed since
void release();                         // all of them can be opened again

// While it lives, this plugin is being opened
class Opening {
public:
    explicit Opening(const QString& path);
    ~Opening();
    Opening(const Opening&) = delete;
    Opening& operator=(const Opening&) = delete;
};

} // namespace halfstar::guard
