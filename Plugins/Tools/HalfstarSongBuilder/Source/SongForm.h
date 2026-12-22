#pragma once
// From a loop to a song: the forms a song can take, what each track does in each of its sections,
// and writing it in the Arrangement. Functions that take a Project expect its lock to be held.
#include "core/Project.h"

#include <vector>

namespace halfstar::songform {

// What a track does in the music, as far as an arrangement is concerned
enum class Part { Kick, Snare, Hat, Percussion, Drums, Bass, Chords, Lead, Voice };
QString partName(Part part);

// What a track does in a section
enum Cell { Out = 0, In = 1, Late = 2 };    // Late: it comes in halfway

struct Section {
    QString name;
    int bars = 8;
    // One letter for each part that plays: Kick, Snare, Hat, Percussion, Drums, Bass, Chords, Lead,
    // Voice. In lower case, it comes in halfway. "*": everything
    QString parts;
    bool breath = false;        // what is before it stops for a moment, so that it lands
};

struct Form {
    QString id, name, hint;
    std::vector<Section> sections;
};
const std::vector<Form>& forms();

struct Row {
    int track = 0;
    QString name;
    QColor color;
    Part part = Part::Lead;
};

struct Plan {
    std::vector<Row> rows;
    std::vector<Section> sections;
    std::vector<std::vector<int>> cells;    // [section][row]
    int bars() const;
};

// The tracks heard in the loop section, in the order of the project
std::vector<Row> rows(const Project& p);
Plan plan(const std::vector<Row>& rows, const Form& form, bool shorter);
// What the rows do in one section, following its letters
std::vector<int> cellsFor(const std::vector<Row>& rows, const Section& section);

// Is there something in the Arrangement besides the loop section? It would be lost
bool hasMore(const Project& p);

// What leads to a chorus or a drop: nothing, the drums that stop for a beat, drums and bass for a bar, or a
// snare that plays faster and faster
enum class Breath { None, Beat, Bar, Fill };
struct Options {
    Breath breath = Breath::Beat;
    bool after = false;         // after what is in the Arrangement, instead of in its place
};
// Copies the clips of the loop section where the plan wants them (note clips stay linked), names the
// sections, and moves the loop section to the first one where most tracks play. Returns where the song begins
int write(Project& p, const Plan& plan, const Options& options);

} // namespace halfstar::songform
