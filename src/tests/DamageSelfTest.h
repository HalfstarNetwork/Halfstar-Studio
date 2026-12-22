#pragma once

namespace halfstar {
// --selftest-damage [count] [seed]: files of every kind, damaged at random, never close the application nor
// keep it busy. A file that did stays in the temporary folder, as "halfstar-damaged.<extension>"
int runDamageSelfTest(int count, unsigned seed);
}
