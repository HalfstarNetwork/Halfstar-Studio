#pragma once
#include <QByteArray>

namespace halfstar {
int runSamplingSelfTest();      // --selftest-sampling: what is heard in sounds, the sampler, edits of sounds
int runSoundBankSelfTest();     // SoundFont and SFZ files, a part of the one above
QByteArray soundFontForTests(); // a small .sf2 file
int runBrowserSelfTest();       // the Browser, another one
}
