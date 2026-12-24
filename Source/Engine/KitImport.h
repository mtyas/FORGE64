#pragma once
#include <JuceHeader.h>
#include <algorithm>
#include <map>
#include <regex>
#include <tuple>
#include <vector>

// Reads drum kits made for other samplers: a folder of one-shots, SFZ (.sfz) and DecentSampler (.dspreset).
// Only what a pad can hold is taken: samples, their keys, velocity or round-robin layers, choke groups, level, tune and pan.
namespace f64 {

struct KitSound
{
    juce::String name;
    juce::Array<juce::File> files;       // softest first, or in playing order
    int   note = -1;                     // the MIDI key, -1 = none (folders)
    int   layerMode = 0;                 // LayerMode
    int   choke = 0;                     // any number, the same for sounds that cut each other
    float gainDb = 0.f, semitones = 0.f, pan = 0.f;
};

struct Kit
{
    juce::String name, error;
    std::vector<KitSound> sounds;
    int missing = 0;                     // samples the file names that are not there
};

namespace kitimport {

struct Region
{
    juce::File file;
    juce::String label;
    int lo = 0, hi = 127, root = -1, velLo = 0, seq = 1, group = 0, offBy = 0;
    double randLo = 0.0;
    float gainDb = 0.f, semitones = 0.f, pan = 0.f;
};

inline bool isAudio(const juce::File& f) { return f.hasFileExtension("wav;aif;aiff;flac;ogg;mp3"); }

inline juce::File resolve(const juce::File& folder, juce::String path)
{
    path = path.trim().replaceCharacter('\\', '/');
    return path.isEmpty() ? juce::File() : juce::File::isAbsolutePath(path) ? juce::File(path) : folder.getChildFile(path);
}

// 0-127, or a name: c4 = 60, a#3, eb2
inline int noteNumber(const juce::String& text)
{
    const auto s = text.trim().toLowerCase();
    if (s.isEmpty())
        return -1;
    if (juce::CharacterFunctions::isDigit(s[0]) || (s[0] == '-' && s.length() > 1))
        return s.getIntValue();
    static const int semitone[7] = { 9, 11, 0, 2, 4, 5, 7 }; // a to g
    if (s[0] < 'a' || s[0] > 'g')
        return -1;
    int n = semitone[(int) (s[0] - 'a')], i = 1;
    if (s[1] == '#')      { ++n; ++i; }
    else if (s[1] == 'b') { --n; ++i; }
    return n + 12 * (s.substring(i).getIntValue() + 1);
}

// One pad per key: its samples become layers
inline Kit fromRegions(const std::vector<Region>& regions, const juce::String& name)
{
    Kit kit;
    kit.name = name;
    std::map<int, std::vector<Region>> byKey;
    // Sounds that silence another group and that group get one choke group between them
    std::map<int, int> joined;
    const auto chokeOf = [&joined](int g) { while (joined.count(g) > 0 && joined[g] != g) g = joined[g]; return g; };
    for (const auto& r : regions)
    {
        if (! r.file.existsAsFile() || ! isAudio(r.file))
        {
            ++kit.missing;
            continue;
        }
        const int key = r.lo == r.hi || r.root < r.lo || r.root > r.hi ? r.lo : r.root;
        byKey[juce::jlimit(0, 127, key)].push_back(r);
        if (r.offBy != 0)
        {
            const int a = chokeOf(r.offBy), b = r.group != 0 ? chokeOf(r.group) : a;
            joined[b] = a;
            joined[a] = a;
        }
    }
    for (auto& [key, list] : byKey)
    {
        std::stable_sort(list.begin(), list.end(), [](const Region& a, const Region& b)
        {
            return std::tie(a.velLo, a.seq, a.randLo) < std::tie(b.velLo, b.seq, b.randLo);
        });
        const bool velocity = std::any_of(list.begin(), list.end(), [&](const Region& r) { return r.velLo != list.front().velLo; });
        const bool random = std::any_of(list.begin(), list.end(), [&](const Region& r) { return r.randLo > 0.0; });

        KitSound s;
        s.note = key;
        s.layerMode = velocity ? 0 : random ? 2 : 1;
        const Region* last = nullptr;
        for (const auto& r : list)
        {
            // A pad has one kind of layers: of the variations at one loudness, the first. Of several microphones too.
            if (last != nullptr && (velocity ? r.velLo == last->velLo : r.seq == last->seq && r.randLo <= last->randLo))
                continue;
            last = &r;
            s.files.add(r.file);
        }
        const auto& first = velocity ? *last : list.front(); // the loudest speaks for the pad
        s.name = first.label.isNotEmpty() ? first.label : first.file.getFileNameWithoutExtension();
        s.gainDb = first.gainDb;
        s.semitones = first.semitones;
        s.pan = first.pan;
        const int group = first.offBy != 0 ? first.offBy : first.group;
        s.choke = joined.count(group) > 0 ? chokeOf(group) : 0;
        kit.sounds.push_back(std::move(s));
    }
    if (kit.sounds.empty())
        kit.error = kit.missing > 0 ? "None of its samples were found." : "There are no samples in it.";
    return kit;
}

// Comments gone, #include files put in, #define names replaced
inline juce::String sfzText(const juce::File& file, const juce::File& root, std::map<juce::String, juce::String>& defines, int depth = 0)
{
    if (depth > 8 || file.getSize() > 16 * 1024 * 1024)
        return {};
    auto text = file.loadFileAsString();
    for (int start; (start = text.indexOf("/*")) >= 0;)
    {
        const int end = text.indexOf(start + 2, "*/");
        text = text.substring(0, start) + " " + (end < 0 ? juce::String() : text.substring(end + 2));
    }
    juce::StringArray out;
    for (auto line : juce::StringArray::fromLines(text))
    {
        line = line.upToFirstOccurrenceOf("//", false, false).trim();
        if (line.startsWith("#define"))
        {
            const auto words = juce::StringArray::fromTokens(line, " \t", "");
            if (words.size() >= 3)
                defines[words[1]] = words[2];
            continue;
        }
        // The longest name first: $KICKVOL is not $KICK
        for (auto d = defines.rbegin(); d != defines.rend(); ++d)
            line = line.replace(d->first, d->second);
        if (line.startsWith("#include"))
            out.add(sfzText(resolve(root, line.fromFirstOccurrenceOf("\"", false, false).upToLastOccurrenceOf("\"", false, false)), root, defines, depth + 1));
        else
            out.add(line);
    }
    return out.joinIntoString("\n");
}

using Opcodes = std::map<juce::String, juce::String>;

// name=value pairs; values may contain spaces ("sample=Big Kick.wav key=36")
inline void readOpcodes(const juce::String& text, Opcodes& into)
{
    for (const auto& line : juce::StringArray::fromLines(text))
    {
        int eq = line.indexOfChar('=');
        while (eq > 0)
        {
            const auto isNameChar = [&](int i) { const auto c = line[i]; return juce::CharacterFunctions::isLetterOrDigit(c) || c == '_'; };
            int from = eq;
            while (from > 0 && isNameChar(from - 1))
                --from;
            // The value ends where the next name starts
            int next = line.indexOfChar(eq + 1, '='), end = line.length();
            if (next > 0)
            {
                end = next;
                while (end > eq + 1 && isNameChar(end - 1))
                    --end;
            }
            into[line.substring(from, eq).toLowerCase()] = line.substring(eq + 1, end).trim();
            eq = next;
        }
    }
}

inline Kit loadSfz(const juce::File& file)
{
    std::map<juce::String, juce::String> defines;
    const auto text = sfzText(file, file.getParentDirectory(), defines);
    Opcodes control, global, master, group, region;
    std::vector<Region> regions;

    for (int at = text.indexOfChar('<'); at >= 0;)
    {
        const int close = text.indexOfChar(at, '>');
        if (close < 0)
            break;
        const auto header = text.substring(at + 1, close).trim().toLowerCase();
        at = text.indexOfChar(close, '<');
        const auto body = text.substring(close + 1, at < 0 ? text.length() : at);
        if (header == "control")     readOpcodes(body, control);
        else if (header == "global") { global.clear(); master.clear(); group.clear(); readOpcodes(body, global); }
        else if (header == "master") { master.clear(); group.clear(); readOpcodes(body, master); }
        else if (header == "group")  { group.clear(); readOpcodes(body, group); }
        else if (header == "region")
        {
            auto all = global;
            for (const auto* level : { &master, &group })
                for (const auto& [k, v] : *level)
                    all[k] = v;
            readOpcodes(body, all);

            const auto text2 = [&](const char* k) { const auto it = all.find(k); return it == all.end() ? juce::String() : it->second; };
            const auto number = [&](const char* k, double fallback) { const auto v = text2(k); return v.isEmpty() ? fallback : v.getDoubleValue(); };
            const auto trigger = text2("trigger");
            if (text2("sample").isEmpty() || text2("sample").startsWithChar('*') || trigger.startsWith("release") || number("end", 0) < 0)
                continue; // built-in waves, key-up noises, and regions that only silence others
            Region r;
            r.file = resolve(file.getParentDirectory(), control["default_path"].replaceCharacter('\\', '/') + text2("sample"));
            r.label = text2("region_label").isNotEmpty() ? text2("region_label") : text2("group_label");
            if (text2("key").isNotEmpty())
                r.lo = r.hi = r.root = noteNumber(text2("key"));
            if (text2("lokey").isNotEmpty())           r.lo = noteNumber(text2("lokey"));
            if (text2("hikey").isNotEmpty())           r.hi = noteNumber(text2("hikey"));
            if (text2("pitch_keycenter").isNotEmpty()) r.root = noteNumber(text2("pitch_keycenter"));
            if (r.lo < 0 || r.hi < r.lo)
                continue; // played by a pedal or controller only
            const int shift = juce::roundToInt(control["note_offset"].getDoubleValue() + 12.0 * control["octave_offset"].getDoubleValue());
            r.lo += shift; r.hi += shift; r.root += shift;
            r.velLo  = (int) number("lovel", 0);
            r.seq    = (int) number("seq_position", 1);
            r.randLo = number("lorand", 0);
            r.group  = (int) number("group", number("polyphony_group", 0));
            r.offBy  = (int) number("off_by", 0);
            r.gainDb = (float) (number("volume", 0) + number("group_volume", 0) + number("master_volume", 0) + number("global_volume", 0));
            r.semitones = (float) (number("transpose", 0) + number("tune", number("pitch", 0)) / 100.0);
            r.pan    = (float) (number("pan", 0) / 100.0);
            regions.push_back(r);
        }
    }
    return fromRegions(regions, file.getFileNameWithoutExtension());
}

inline Kit loadDecentSampler(const juce::File& file)
{
    const auto xml = juce::parseXML(file);
    if (xml == nullptr)
    {
        Kit kit;
        kit.error = "It can't be read.";
        return kit;
    }
    std::vector<Region> regions;
    for (const auto* groups : xml->getChildWithTagNameIterator("groups"))
        for (const auto* group : groups->getChildWithTagNameIterator("group"))
            for (const auto* sample : group->getChildWithTagNameIterator("sample"))
            {
                const auto text = [&](const char* k)
                {
                    for (const auto* e : { sample, group, groups })
                        if (e->hasAttribute(k))
                            return e->getStringAttribute(k);
                    return juce::String();
                };
                const auto number = [&](const char* k, double fallback) { const auto v = text(k); return v.isEmpty() ? fallback : v.getDoubleValue(); };
                if (text("trigger") == "release" || text("path").isEmpty())
                    continue;
                Region r;
                r.file = resolve(file.getParentDirectory(), text("path"));
                r.root = noteNumber(text("rootNote"));
                r.lo   = text("loNote").isEmpty() ? juce::jmax(0, r.root) : noteNumber(text("loNote"));
                r.hi   = text("hiNote").isEmpty() ? (text("loNote").isEmpty() ? r.lo : 127) : noteNumber(text("hiNote"));
                r.velLo = (int) number("loVel", 0);
                r.seq   = (int) number("seqPosition", 1);
                r.randLo = text("seqMode").contains("random") ? (r.seq - 1) * 0.01 : 0.0;
                const auto level = [](const juce::String& v)
                {
                    return v.isEmpty() ? 0.f : v.containsIgnoreCase("db") ? v.getFloatValue() : juce::Decibels::gainToDecibels(v.getFloatValue());
                };
                r.gainDb = level(sample->getStringAttribute("volume")) + level(group->getStringAttribute("volume")) + level(groups->getStringAttribute("volume"));
                r.semitones = (float) (sample->getDoubleAttribute("tuning") + group->getDoubleAttribute("tuning") + group->getDoubleAttribute("groupTuning") + groups->getDoubleAttribute("globalTuning"));
                r.pan = (float) (number("pan", 0) / 100.0);
                // Groups that silence each other's tags: one choke group per tag
                const auto silenced = juce::StringArray::fromTokens(text("silencedByTags"), ", ", "");
                const auto tags = juce::StringArray::fromTokens(text("tags"), ", ", "");
                const auto idOf = [](const juce::String& tag) { return (tag.hashCode() & 0xffffff) + 1; };
                for (const auto& tag : silenced)
                    if (tag.isNotEmpty() && r.offBy == 0)
                        r.offBy = idOf(tag);
                for (const auto& tag : tags)
                    if (tag.isNotEmpty() && (r.group == 0 || silenced.contains(tag)))
                        r.group = idOf(tag);
                regions.push_back(r);
            }
    return fromRegions(regions, file.getFileNameWithoutExtension());
}

// "Snare_v3" or "Hat vel2 rr1": the sound's name, and which layer of it this is
struct LayerName { juce::String sound; int velocity = 0, robin = 0; };

inline LayerName splitName(const juce::String& fileName)
{
    LayerName result;
    auto name = fileName.toStdString();
    static const std::regex suffix("^(.+?)[ _.-]+(v|vel|velocity|rr|robin|roundrobin|layer)[ _.-]?([0-9]{1,3})$", std::regex::icase);
    std::smatch m;
    while (std::regex_match(name, m, suffix))
    {
        const auto kind = juce::String(m[2].str()).toLowerCase();
        const int number = juce::String(m[3].str()).getIntValue();
        (kind.startsWith("r") ? result.robin : result.velocity) = number;
        const auto shorter = m[1].str();
        name = shorter;
    }
    result.sound = juce::String::fromUTF8(name.c_str());
    return result;
}

inline Kit loadFolder(const juce::File& folder)
{
    Kit kit;
    kit.name = folder.getFileName();
    juce::Array<juce::File> files;
    for (const bool deep : { false, true })
        if (files.isEmpty())
            for (const auto& f : folder.findChildFiles(juce::File::findFiles, deep))
                if (isAudio(f) && ! f.getFileName().startsWithChar('.'))
                    files.add(f);
    std::sort(files.begin(), files.end(), [](const juce::File& a, const juce::File& b)
    {
        const int folders = a.getParentDirectory().getFullPathName().compareNatural(b.getParentDirectory().getFullPathName());
        return folders != 0 ? folders < 0 : a.getFileName().compareNatural(b.getFileName()) < 0;
    });

    struct Layer { juce::File file; LayerName name; };
    std::vector<std::vector<Layer>> sounds;
    std::map<juce::String, size_t> known;
    for (const auto& f : files)
    {
        const auto name = splitName(f.getFileNameWithoutExtension());
        const auto id = f.getParentDirectory().getFullPathName() + "/" + name.sound.toLowerCase();
        if (known.count(id) == 0)
        {
            known[id] = sounds.size();
            sounds.push_back({});
        }
        sounds[known[id]].push_back({ f, name });
    }
    for (auto& layers : sounds)
    {
        std::stable_sort(layers.begin(), layers.end(), [](const Layer& a, const Layer& b)
        {
            return std::tie(a.name.velocity, a.name.robin) < std::tie(b.name.velocity, b.name.robin);
        });
        KitSound s;
        s.name = layers.front().name.sound;
        const bool velocity = layers.front().name.velocity != layers.back().name.velocity;
        s.layerMode = velocity || layers.size() == 1 ? 0 : 1;
        int last = -1;
        for (const auto& l : layers)
        {
            if (velocity && l.name.velocity == last)
                continue;
            last = l.name.velocity;
            s.files.add(l.file);
        }
        kit.sounds.push_back(std::move(s));
    }
    if (kit.sounds.empty())
        kit.error = "There are no audio files in it.";
    return kit;
}

} // namespace kitimport

inline bool isKitFile(const juce::File& f) { return f.isDirectory() || f.hasFileExtension("sfz;dspreset"); }

inline Kit loadKit(const juce::File& f)
{
    if (f.isDirectory())                 return kitimport::loadFolder(f);
    if (f.hasFileExtension("sfz"))       return kitimport::loadSfz(f);
    if (f.hasFileExtension("dspreset"))  return kitimport::loadDecentSampler(f);
    Kit kit;
    kit.error = "That kind of file can't be imported.";
    return kit;
}

} // namespace f64
