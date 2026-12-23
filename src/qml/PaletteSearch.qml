// How well a command answers what is typed in the palette. Every word that is typed must be there, in any
// order: best at the beginning of a word of its title, then in the other words it is known by. Initials work
// too ("pr" for Piano roll)
import QtQml

QtObject {
    function plain(text) { return text.toLowerCase().normalize("NFD").replace(/[\u0300-\u036f]/g, "") }

    // Higher is better; -1: it does not answer
    function score(title, words, query) {
        const t = plain(title), w = plain(words), all = plain(query).split(/\s+/).filter(x => x !== "")
        let sum = 0
        for (const word of all) {
            const best = Math.max(place(t, word), place(w, word) / 2)
            if (best <= 0) return all.length === 1 && word.length < 5 && initials(t, word, 0, true) ? 1 : -1
            sum += best
        }
        return sum
    }
    function place(text, word) {
        const starts = (at) => at === 0 || !/[a-z0-9]/.test(text[at - 1])
        for (let at = text.indexOf(word); at >= 0; at = text.indexOf(word, at + 1))
            if (starts(at)) {
                const end = text[at + word.length]
                return (at === 0 ? 260 : 200) - Math.min(at, 90) + (end === undefined || !/[a-z0-9]/.test(end) ? 40 : 0)
            }
        const inside = word.length > 2 ? text.indexOf(word) : -1
        return inside < 0 ? 0 : 90 - Math.min(inside, 80)
    }
    // Each letter begins a word, or follows the one before
    function initials(text, letters, from, first) {
        if (letters === "") return true
        for (let i = from; i < text.length; ++i) {
            const begins = i === 0 || text[i - 1] === " "
            if (text[i] === letters[0] && (begins || (!first && i === from)) && initials(text, letters.slice(1), i + 1, false)) return true
        }
        return false
    }
}
