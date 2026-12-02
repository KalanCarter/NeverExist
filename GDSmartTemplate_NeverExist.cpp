// Updated: reference-backed lookup and explicit evidence audit.
// Missing exported function bodies are NOT fabricated.
// ============================================================
// GEOMETRY DASH SMART TEMPLATE RECONSTRUCTION
// ============================================================
//
// Target:
//     Geometry Dash 2.2091
//
// Language:
//     C++20
//
// Project:
//     GDSmartTemplate
//
// ============================================================
//
// IMPLEMENTED SYSTEMS
//
//  1. Nine-character Smart Template patterns
//  2. Grid position mapping
//  3. Horizontal flipping
//  4. Vertical flipping
//  5. Character transformations
//  6. Character rotations
//  7. Complete pattern transformations
//  8. Occupancy simplification
//  9. Connected-pattern simplification
// 10. Forbidden-cell masks
// 11. Forbidden-cell transformation
// 12. Template rules
// 13. Template candidates
// 14. Seven dictionary slots
// 15. Exact dictionary lookup
// 16. Connected fallback
// 17. Occupancy fallback
// 18. Connected + occupancy fallback
// 19. Weighted candidate selection
// 20. Dictionary statistics
// 21. Pattern debugging
// 22. Fallback lookup tracing
// 23. Automated regression tests
//
// ============================================================
//
// RELEVANT GHIDRA FUNCTIONS
//
// FUN_1403ba3e0 : Character rotation
// FUN_1403ba7d0 : Pattern rotation
// FUN_1403bab30 : Pattern flipping
// FUN_1403b9000 : Dictionary lookup
// FUN_1403b7f80 : Matching controller
// FUN_1403b7ce0 : Occupancy simplification
// FUN_1403b7540 : Connected simplification
// FUN_1403b7df0 : Suffix fallback
// FUN_1403b8e90 : Weighted selection
//
// ============================================================
//
// RECONSTRUCTION WARNING
//
// This program is a standalone reconstruction.
//
// Some transformations and dictionary stages are prototypes.
// Their behavior has not yet been verified against the actual
// Geometry Dash executable.
//
// The forbidden-cell system is a custom extension.
//
// ============================================================

#include <iostream>
#include <string>
#include <vector>
#include <array>
#include <map>
#include <set>
#include <random>
#include <algorithm>
#include <stdexcept>
#include <cstdint>
#include <iomanip>
#include <utility>
#include <limits>
#include <fstream>
#include <sstream>
#include <optional>
#include <filesystem>
#include <cctype>

using namespace std;

// ============================================================
// CONFIGURATION
// ============================================================

constexpr int PATTERN_SIZE = 9;
constexpr int NEIGHBOR_COUNT = 8;

constexpr bool ENABLE_EXACT_MATCHING = true;
constexpr bool ENABLE_CONNECTED_FALLBACK = true;
constexpr bool ENABLE_OCCUPANCY_FALLBACK = true;
constexpr bool ENABLE_CONNECTED_OCCUPANCY_FALLBACK = true;

constexpr bool ENABLE_LOOKUP_TRACE = true;

// ============================================================
// SMART PATTERN
// ============================================================

struct SmartPattern
{
    array<char, PATTERN_SIZE> cells{};

    SmartPattern()
    {
        cells.fill('0');
    }

    explicit SmartPattern(const string& value)
    {
        if (value.size() != PATTERN_SIZE)
        {
            throw invalid_argument(
                "SmartPattern must contain exactly 9 characters."
            );
        }

        for (int i = 0; i < PATTERN_SIZE; ++i)
        {
            cells[i] = value[i];
        }
    }

    string toString() const
    {
        return string(cells.begin(), cells.end());
    }

    char& operator[](int index)
    {
        return cells.at(index);
    }

    const char& operator[](int index) const
    {
        return cells.at(index);
    }

    bool operator==(const SmartPattern& other) const
    {
        return cells == other.cells;
    }

    bool operator!=(const SmartPattern& other) const
    {
        return !(*this == other);
    }
};

// ============================================================
// GRID COORDINATES
//
// Current prototype:
//
//       7 8 6
//       3 0 4
//       2 1 5
//
// ============================================================

struct GridPoint
{
    int x;
    int y;
};

constexpr array<GridPoint, PATTERN_SIZE> GRID_POSITIONS
{ {
    { 0,  0 },
    { 0, -1 },
    { -1, -1 },
    { -1,  0 },
    { 1,  0 },
    { 1, -1 },
    { 1,  1 },
    { -1,  1 },
    { 0,  1 }
} };

int findGridIndex(int x, int y)
{
    for (int i = 0; i < PATTERN_SIZE; ++i)
    {
        if (GRID_POSITIONS[i].x == x &&
            GRID_POSITIONS[i].y == y)
        {
            return i;
        }
    }

    throw logic_error("Invalid grid coordinate.");
}

// ============================================================
// CHARACTER MAPPINGS
// ============================================================

const string CHARACTER_SET =
"23456789ABCDEFGHIJKL";

const string FLIP_X_MAPPING =
"32548967CDABGHEFKLIJ";

const string FLIP_Y_MAPPING =
"4523ABCD6789IJKLEFGH";

const string ROTATE_90_MAPPING =
"3524GHKLEFIJ89CD67AB";

// ============================================================
// CHARACTER REMAPPING
// ============================================================

char remapCharacter(
    char value,
    const string& source,
    const string& destination
)
{
    size_t index = source.find(value);

    if (index == string::npos)
    {
        return value;
    }

    if (index >= destination.size())
    {
        throw logic_error(
            "Character mapping length mismatch."
        );
    }

    return destination[index];
}

// ============================================================
// CHARACTER FLIPPING
// ============================================================

char flipCharacter(
    char value,
    bool flipX,
    bool flipY
)
{
    if (flipX)
    {
        value = remapCharacter(
            value,
            CHARACTER_SET,
            FLIP_X_MAPPING
        );
    }

    if (flipY)
    {
        value = remapCharacter(
            value,
            CHARACTER_SET,
            FLIP_Y_MAPPING
        );
    }

    return value;
}

// ============================================================
// CHARACTER ROTATION
// ============================================================

char rotateCharacter(
    char value,
    int quarterTurns
)
{
    quarterTurns =
        ((quarterTurns % 4) + 4) % 4;

    for (int turn = 0;
        turn < quarterTurns;
        ++turn)
    {
        value = remapCharacter(
            value,
            CHARACTER_SET,
            ROTATE_90_MAPPING
        );
    }

    return value;
}

// ============================================================
// POSITION MAPPING
// ============================================================

array<int, PATTERN_SIZE> makePositionMapping(
    bool flipX,
    bool flipY,
    int quarterTurns
)
{
    array<int, PATTERN_SIZE> result{};

    quarterTurns =
        ((quarterTurns % 4) + 4) % 4;

    for (int source = 0;
        source < PATTERN_SIZE;
        ++source)
    {
        int x = GRID_POSITIONS[source].x;
        int y = GRID_POSITIONS[source].y;

        if (flipX)
        {
            x = -x;
        }

        if (flipY)
        {
            y = -y;
        }

        for (int turn = 0;
            turn < quarterTurns;
            ++turn)
        {
            int newX = y;
            int newY = -x;

            x = newX;
            y = newY;
        }

        int destination = findGridIndex(x, y);

        result[destination] = source;
    }

    return result;
}

// ============================================================
// FULL PATTERN TRANSFORMATION
// ============================================================

SmartPattern transformPattern(
    const SmartPattern& input,
    bool flipX,
    bool flipY,
    int quarterTurns
)
{
    SmartPattern result;

    auto positions = makePositionMapping(
        flipX,
        flipY,
        quarterTurns
    );

    for (int destination = 0;
        destination < PATTERN_SIZE;
        ++destination)
    {
        int source = positions[destination];

        char value = input[source];

        value = flipCharacter(
            value,
            flipX,
            flipY
        );

        value = rotateCharacter(
            value,
            quarterTurns
        );

        result[destination] = value;
    }

    return result;
}

// ============================================================
// FLIP PATTERN
// ============================================================

SmartPattern flipPattern(
    const SmartPattern& input,
    bool flipX,
    bool flipY
)
{
    return transformPattern(
        input,
        flipX,
        flipY,
        0
    );
}

// ============================================================
// ROTATE PATTERN
// ============================================================

SmartPattern rotatePattern(
    const SmartPattern& input,
    int quarterTurns
)
{
    return transformPattern(
        input,
        false,
        false,
        quarterTurns
    );
}

// ============================================================
// OCCUPANCY SIMPLIFICATION
//
// Preserve center character.
//
// For positions 1 through 8:
//     '0' -> '0'
//     '1' -> '1'
//     anything else -> '1'
//
// ============================================================

SmartPattern simplifyOccupancy(
    const SmartPattern& input
)
{
    SmartPattern result = input;

    for (int i = 1;
        i < PATTERN_SIZE;
        ++i)
    {
        if (result[i] != '0' &&
            result[i] != '1')
        {
            result[i] = '1';
        }
    }

    return result;
}

// ============================================================
// CONNECTED SIMPLIFICATION
//
// Current reconstruction of FUN_1403b7540.
//
// This function requires additional comparison against
// the original executable.
//
// ============================================================

struct SimplificationResult
{
    SmartPattern pattern;
    bool changed = false;
};

bool characterInSet(
    char value,
    const string& values
)
{
    return values.find(value) != string::npos;
}

SimplificationResult simplifyConnected(
    const SmartPattern& input
)
{
    SmartPattern result = input;

    bool changed = false;

    auto replace = [&](int index, char value)
        {
            if (result[index] != value)
            {
                result[index] = value;
                changed = true;
            }
        };

    // --------------------------------------------------------
    // Neighbor group 1
    // --------------------------------------------------------

    if (characterInSet(
        result[1],
        "45ABCDIJKL"))
    {
        replace(1, '0');
    }

    if (characterInSet(result[5], "45ABCD") ||
        (characterInSet(result[5], "IJKL") &&
            result[5] != result[3]))
    {
        replace(5, '0');
    }

    if (characterInSet(result[6], "45ABCD") ||
        (characterInSet(result[6], "IJKL") &&
            result[6] != result[4]))
    {
        replace(6, '0');
    }

    // --------------------------------------------------------
    // Neighbor group 2
    // --------------------------------------------------------

    if (characterInSet(
        result[2],
        "236789EFGH"))
    {
        replace(2, '0');
    }

    if (characterInSet(result[7], "236789") ||
        (characterInSet(result[7], "EFGH") &&
            result[7] != result[3]))
    {
        replace(7, '0');
    }

    if (characterInSet(result[8], "236789") ||
        (characterInSet(result[8], "EFGH") &&
            result[8] != result[4]))
    {
        replace(8, '0');
    }

    // --------------------------------------------------------
    // Side neighbors
    // --------------------------------------------------------

    if (characterInSet(
        result[3],
        "358CGK"))
    {
        replace(3, '0');
    }

    if (characterInSet(
        result[4],
        "246AEI"))
    {
        replace(4, '0');
    }

    // --------------------------------------------------------
    // Center-dependent rules
    // --------------------------------------------------------

    if (characterInSet(
        result[0],
        "26E"))
    {
        replace(3, '0');
        replace(5, '0');
        replace(1, '0');
    }
    else if (characterInSet(
        result[0],
        "38G"))
    {
        replace(4, '0');
        replace(6, '0');
        replace(1, '0');
    }
    else if (characterInSet(
        result[0],
        "4AI"))
    {
        replace(3, '0');
        replace(2, '0');
        replace(7, '0');
    }
    else if (characterInSet(
        result[0],
        "5CK"))
    {
        replace(4, '0');
        replace(2, '0');
        replace(8, '0');
    }

    // --------------------------------------------------------
    // Diagonal normalization
    // --------------------------------------------------------

    for (int i : {5, 6, 7, 8})
    {
        if (result[i] != '0' &&
            result[i] != '1')
        {
            replace(i, '1');
        }
    }

    // --------------------------------------------------------
    // Diagonal dependencies
    // --------------------------------------------------------

    if (result[5] != '0' &&
        (result[1] == '0' ||
            result[3] == '0' ||
            result[1] == '2' ||
            result[3] == '2'))
    {
        replace(5, '0');
    }

    if (result[6] != '0' &&
        (result[1] == '0' ||
            result[4] == '0' ||
            result[1] == '3' ||
            result[4] == '3'))
    {
        replace(6, '0');
    }

    if (result[7] != '0' &&
        (result[2] == '0' ||
            result[3] == '0' ||
            result[2] == '4' ||
            result[3] == '4'))
    {
        replace(7, '0');
    }

    if (result[8] != '0' &&
        (result[2] == '0' ||
            result[4] == '0' ||
            result[2] == '5' ||
            result[4] == '5'))
    {
        replace(8, '0');
    }

    // --------------------------------------------------------
    // Empty diagonal special case
    // --------------------------------------------------------

    if (result[5] == '0' &&
        result[6] == '0' &&
        result[7] == '0' &&
        result[8] == '0')
    {
        if (result[1] != '0' &&
            result[3] == '0' &&
            result[4] == '0')
        {
            replace(1, '1');
        }

        if (result[2] != '0' &&
            result[3] == '0' &&
            result[4] == '0')
        {
            replace(2, '1');
        }

        if (result[3] != '0' &&
            result[1] == '0' &&
            result[2] == '0')
        {
            replace(3, '1');
        }

        if (result[4] != '0' &&
            result[1] == '0' &&
            result[2] == '0')
        {
            replace(4, '1');
        }
    }

    return { result, changed };
}

// ============================================================
// SUFFIX FALLBACK
//
// FUN_1403b7df0
//
// This stage requires four constant bytes from
// DAT_140781f6c.
//
// It remains disabled until those values are verified.
//
// ============================================================

struct OptionalPattern
{
    bool available = false;
    SmartPattern pattern;
};

OptionalPattern simplifySuffix(
    const SmartPattern& input
)
{
    (void)input;

    return {};
}

// ============================================================
// FORBIDDEN CELL SYSTEM
//
// Custom extension.
//
// A forbidden position must contain '0' in the original
// neighborhood.
//
// ============================================================

using ForbiddenMask =
array<bool, PATTERN_SIZE>;

// Template Only: checked = required occupied, unchecked = neverexist.
// Neither state creates a block in the generated level.
enum class TemplateOnlyState : uint8_t { Wildcard = 0, Required = 1, NeverExist = 2 };
using TemplateOnlyStates = array<TemplateOnlyState, PATTERN_SIZE>;

struct TemplateOnlyMasks {
    ForbiddenMask required{};
    ForbiddenMask neverexist{};
};

TemplateOnlyMasks makeTemplateOnlyMasks(const TemplateOnlyStates& states) {
    TemplateOnlyMasks masks;
    for (int i = 1; i < PATTERN_SIZE; ++i) {
        masks.required[i] = states[i] == TemplateOnlyState::Required;
        masks.neverexist[i] = states[i] == TemplateOnlyState::NeverExist;
    }
    return masks;
}

TemplateOnlyState setTemplateOnlyCheckbox(bool templateOnly, bool blockHasToBeHere) {
    if (!templateOnly) return TemplateOnlyState::Wildcard;
    return blockHasToBeHere ? TemplateOnlyState::Required : TemplateOnlyState::NeverExist;
}

const char* templateOnlyTexture(TemplateOnlyState state, int scale) {
    if (state != TemplateOnlyState::NeverExist) return nullptr;
    return scale >= 4 ? "NeverExist-uhd.png" :
           scale >= 2 ? "NeverExist-hd.png" : "NeverExist.png";
}


ForbiddenMask transformForbiddenMask(
    const ForbiddenMask& input,
    bool flipX,
    bool flipY,
    int quarterTurns
)
{
    ForbiddenMask result{};

    auto positions = makePositionMapping(
        flipX,
        flipY,
        quarterTurns
    );

    for (int destination = 0;
        destination < PATTERN_SIZE;
        ++destination)
    {
        result[destination] =
            input[positions[destination]];
    }

    return result;
}

bool passesForbiddenCheck(
    const ForbiddenMask& forbidden,
    const SmartPattern& actual
)
{
    for (int i = 1;
        i < PATTERN_SIZE;
        ++i)
    {
        if (forbidden[i] &&
            actual[i] != '0')
        {
            return false;
        }
    }

    return true;
}

// ============================================================
// TEMPLATE RULE
// ============================================================

struct TemplateRule
{
    string name;

    SmartPattern pattern;

    ForbiddenMask forbidden{}; // neverexist positions
    ForbiddenMask required{};  // Template Only checked positions

    int weight = 1;

    bool allowRotation = true;
    bool allowFlipX = true;
    bool allowFlipY = true;
};

// ============================================================
// TEMPLATE CANDIDATE
// ============================================================

struct TemplateCandidate
{
    size_t ruleIndex = 0;

    int quarterTurns = 0;

    bool flipX = false;
    bool flipY = false;

    int weight = 1;
};

// ============================================================
// DICTIONARY CONFIGURATION
// ============================================================

constexpr int DICTIONARY_PRIMARY = 0x38;
constexpr int DICTIONARY_CONNECTED = 0x40;
constexpr int DICTIONARY_OCCUPANCY = 0x50;
constexpr int DICTIONARY_CONNECTED_OCCUPANCY = 0x60;

constexpr array<int, 7> DICTIONARY_LOOKUP_ORDER
{ {
    0x38,
    0x40,
    0x50,
    0x60,
    0x48,
    0x58,
    0x68
} };

string getStageName(int offset)
{
    switch (offset)
    {
    case 0x38:
        return "exact";

    case 0x40:
        return "connected fallback";

    case 0x50:
        return "occupancy fallback";

    case 0x60:
        return "connected occupancy fallback";

    case 0x48:
        return "unverified fallback 0x48";

    case 0x58:
        return "unverified fallback 0x58";

    case 0x68:
        return "unverified fallback 0x68";

    default:
        return "unknown";
    }
}

// ============================================================
// DICTIONARY STORAGE
// ============================================================

using CandidateList =
vector<TemplateCandidate>;

using TemplateDictionary =
map<string, CandidateList>;

struct TemplateIndexes
{
    map<int, TemplateDictionary> dictionaries;
};

// ============================================================
// DICTIONARY INSERTION
// ============================================================

void insertCandidate(
    TemplateIndexes& indexes,
    int offset,
    const string& key,
    const TemplateCandidate& candidate
)
{
    indexes.dictionaries[offset][key]
        .push_back(candidate);
}

// ============================================================
// BUILD TEMPLATE INDEXES
// ============================================================

TemplateIndexes buildTemplateIndexes(
    const vector<TemplateRule>& rules
)
{
    TemplateIndexes indexes;

    for (int offset : DICTIONARY_LOOKUP_ORDER)
    {
        indexes.dictionaries[offset] = {};
    }

    for (size_t ruleIndex = 0;
        ruleIndex < rules.size();
        ++ruleIndex)
    {
        const TemplateRule& rule =
            rules[ruleIndex];

        int maximumFlipX =
            rule.allowFlipX ? 1 : 0;

        int maximumFlipY =
            rule.allowFlipY ? 1 : 0;

        int rotationCount =
            rule.allowRotation ? 4 : 1;

        for (int fx = 0;
            fx <= maximumFlipX;
            ++fx)
        {
            for (int fy = 0;
                fy <= maximumFlipY;
                ++fy)
            {
                for (int rotation = 0;
                    rotation < rotationCount;
                    ++rotation)
                {
                    SmartPattern transformed =
                        transformPattern(
                            rule.pattern,
                            fx != 0,
                            fy != 0,
                            rotation
                        );

                    TemplateCandidate candidate;

                    candidate.ruleIndex = ruleIndex;
                    candidate.quarterTurns = rotation;
                    candidate.flipX = fx != 0;
                    candidate.flipY = fy != 0;
                    candidate.weight =
                        max(0, rule.weight);

                    // ----------------------------------------
                    // Exact dictionary
                    // ----------------------------------------

                    if (ENABLE_EXACT_MATCHING)
                    {
                        insertCandidate(
                            indexes,
                            DICTIONARY_PRIMARY,
                            transformed.toString(),
                            candidate
                        );
                    }

                    // ----------------------------------------
                    // Connected dictionary
                    // ----------------------------------------

                    SmartPattern connected =
                        simplifyConnected(
                            transformed
                        ).pattern;

                    if (ENABLE_CONNECTED_FALLBACK)
                    {
                        insertCandidate(
                            indexes,
                            DICTIONARY_CONNECTED,
                            connected.toString(),
                            candidate
                        );
                    }

                    // ----------------------------------------
                    // Occupancy dictionary
                    // ----------------------------------------

                    SmartPattern occupied =
                        simplifyOccupancy(
                            transformed
                        );

                    if (ENABLE_OCCUPANCY_FALLBACK)
                    {
                        insertCandidate(
                            indexes,
                            DICTIONARY_OCCUPANCY,
                            occupied.toString(),
                            candidate
                        );
                    }

                    // ----------------------------------------
                    // Connected + occupancy dictionary
                    // ----------------------------------------

                    SmartPattern combined =
                        simplifyOccupancy(
                            connected
                        );

                    if (ENABLE_CONNECTED_OCCUPANCY_FALLBACK)
                    {
                        insertCandidate(
                            indexes,
                            DICTIONARY_CONNECTED_OCCUPANCY,
                            combined.toString(),
                            candidate
                        );
                    }
                }
            }
        }
    }

    return indexes;
}

// ============================================================
// LOOKUP RESULT
// ============================================================

struct MatchResult
{
    CandidateList candidates;

    string stage = "no match";

    int dictionaryOffset = -1;
};

// ============================================================
// CREATE LOOKUP KEY
// ============================================================

OptionalPattern makeLookupKey(
    int offset,
    const SmartPattern& actual
)
{
    switch (offset)
    {
    case DICTIONARY_PRIMARY:
        return {
            true,
            actual
        };

    case DICTIONARY_CONNECTED:
        return {
            true,
            simplifyConnected(actual).pattern
        };

    case DICTIONARY_OCCUPANCY:
        return {
            true,
            simplifyOccupancy(actual)
        };

    case DICTIONARY_CONNECTED_OCCUPANCY:
        return {
            true,
            simplifyOccupancy(
                simplifyConnected(actual).pattern
            )
        };

    default:
        return {};
    }
}

// ============================================================
// VALIDATE CANDIDATE
// ============================================================

bool validateCandidate(
    const vector<TemplateRule>& rules,
    const TemplateCandidate& candidate,
    const SmartPattern& actual
)
{
    if (candidate.ruleIndex >= rules.size())
    {
        return false;
    }

    const TemplateRule& rule =
        rules[candidate.ruleIndex];

    ForbiddenMask transformedForbidden =
        transformForbiddenMask(
            rule.forbidden,
            candidate.flipX,
            candidate.flipY,
            candidate.quarterTurns
        );

    ForbiddenMask transformedRequired = transformForbiddenMask(
        rule.required, candidate.flipX, candidate.flipY, candidate.quarterTurns);
    for (int i = 1; i < PATTERN_SIZE; ++i) {
        if (transformedForbidden[i] && transformedRequired[i]) return false;
        if (transformedRequired[i] && actual[i] == '0') return false;
    }
    return passesForbiddenCheck(transformedForbidden, actual);
}

// ============================================================
// FIND TEMPLATE CANDIDATES
// ============================================================

MatchResult findTemplateCandidates(
    const vector<TemplateRule>& rules,
    const TemplateIndexes& indexes,
    const SmartPattern& actual
)
{
    for (int offset : DICTIONARY_LOOKUP_ORDER)
    {
        OptionalPattern key =
            makeLookupKey(offset, actual);

        if (!key.available)
        {
            continue;
        }

        auto dictionaryIterator =
            indexes.dictionaries.find(offset);

        if (dictionaryIterator ==
            indexes.dictionaries.end())
        {
            continue;
        }

        auto entryIterator =
            dictionaryIterator->second.find(
                key.pattern.toString()
            );

        if (entryIterator ==
            dictionaryIterator->second.end())
        {
            continue;
        }

        MatchResult result;

        result.stage =
            getStageName(offset);

        result.dictionaryOffset = offset;

        for (const TemplateCandidate& candidate :
            entryIterator->second)
        {
            if (validateCandidate(
                rules,
                candidate,
                actual))
            {
                result.candidates.push_back(candidate);
            }
        }

        if (!result.candidates.empty())
        {
            return result;
        }
    }

    return {};
}

// ============================================================
// FUN_1403b9000: GHIDRA-GROUNDED LOOKUP ORDER
//
// Original code checks the exact dictionary first. If it has a
// nonempty entry, it immediately performs weighted selection.
// Otherwise, when param_3 == 0, it traverses 4 dictionary slots,
// or 7 when param_4 != 0. Each slot tries four transforms in
// normal mode, or seven in extended mode:
//   -1 identity, 0 connected, 1 occupancy, 2 occupancy(connected),
//    3 suffix(connected), 4 suffix(occupancy),
//    5 suffix(occupancy(connected)).
//
// The 0x38 slot in the decompilation calls an overloaded lookup
// on each transformed key; here we model this as a direct exact
// dictionary probe, without recursively searching fallback slots.
// The other slots hold string keys referring to original template
// keys, which we resolve against the rules rather than claiming
// the prototype's CandidateList has the same Cocos2d structure.
// ============================================================

struct GameLookupOptions
{
    bool suppressFallback = false;  // param_3 != 0
    bool extendedFallback = false;  // param_4 != 0
    optional<string> suffixConstant;
};

struct GameLookupResult
{
    MatchResult match;
    int transformIndex = -2;
    int attemptedProbes = 0;
    bool usedFallback = false;
};

optional<string> gameTransformKey(const SmartPattern& pattern,
    int transformIndex,
    const optional<string>& suffix)
{
    if (transformIndex == -1) return pattern.toString();
    const string original = pattern.toString();
    const string connected = simplifyConnected(pattern).pattern.toString();
    const string occupied = simplifyOccupancy(pattern).toString();
    const string combined = simplifyOccupancy(SmartPattern(connected)).toString();
    string result;
    switch (transformIndex)
    {
    case 0: result = connected; break;
    case 1: result = occupied; break;
    case 2: result = combined; break;
    case 3: if (!suffix || suffix->size() != 4) return nullopt;
        result = connected.substr(0, 5) + *suffix; break;
    case 4: if (!suffix || suffix->size() != 4) return nullopt;
        result = occupied.substr(0, 5) + *suffix; break;
    case 5: if (!suffix || suffix->size() != 4) return nullopt;
        result = combined.substr(0, 5) + *suffix; break;
    default: return nullopt;
    }
    // Each original helper returns an empty string if no change.
    // The suffix helper compares against its immediate input.
    if ((transformIndex == 0 && result == original) ||
        (transformIndex == 1 && result == original) ||
        (transformIndex == 2 && (connected == original || result == connected)) ||
        (transformIndex == 3 && result == connected) ||
        (transformIndex == 4 && result == occupied) ||
        (transformIndex == 5 && result == combined)) return nullopt;
    return result;
}

GameLookupResult findGameTemplateCandidates(
    const vector<TemplateRule>& rules,
    const TemplateIndexes& indexes,
    const SmartPattern& actual,
    const GameLookupOptions& options = {})
{
    GameLookupResult result;
    auto probe = [&](int offset, const string& key, int transform,
        bool fallback) -> bool
        {
            ++result.attemptedProbes;
            auto dictionary = indexes.dictionaries.find(offset);
            if (dictionary == indexes.dictionaries.end()) return false;
            auto entry = dictionary->second.find(key);
            if (entry == dictionary->second.end()) return false;
            CandidateList accepted;
            for (const auto& candidate : entry->second)
                if (validateCandidate(rules, candidate, actual))
                    accepted.push_back(candidate);
            if (accepted.empty()) return false;
            result.match.candidates = std::move(accepted);
            result.match.dictionaryOffset = offset;
            result.match.stage = getStageName(offset);
            result.transformIndex = transform;
            result.usedFallback = fallback;
            return true;
        };

    // An exact dictionary hit is resolved before any fallback.
    if (probe(DICTIONARY_PRIMARY, actual.toString(), -1, false))
        return result;
    if (options.suppressFallback) return result;

    const int stageCount = options.extendedFallback ? 7 : 4;
    const int transformCount = options.extendedFallback ? 7 : 4;
    for (int stage = 0; stage < stageCount; ++stage)
    {
        const int offset = DICTIONARY_LOOKUP_ORDER[stage];
        for (int transform = -1; transform < transformCount - 1; ++transform)
        {
            auto key = gameTransformKey(actual, transform, options.suffixConstant);
            if (!key || key->empty()) continue;
            if (probe(offset, *key, transform, true)) return result;
        }
    }
    return result;
}

// ============================================================
// GHIDRA DICTIONARY VALUE MODEL (source-grounded)
//
// FUN_1403b9000 shows that fallback dictionary values are
// CCArray entries containing STRING KEYS, not TemplateCandidate
// objects. Each string is looked up in the primary dictionary.
// The producer of those keys is NOT in the available exports.
// This separate model tests the indirection without asserting
// how the game's dictionary-building function populates it.
// ============================================================

struct GameReferenceIndexes
{
    map<string, CandidateList> primary;
    map<int, map<string, vector<string>>> fallbackReferences;
};

GameReferenceIndexes makeGameReferenceFixture(const TemplateIndexes& prototype)
{
    GameReferenceIndexes out;
    auto primary = prototype.dictionaries.find(DICTIONARY_PRIMARY);
    if (primary != prototype.dictionaries.end())
        out.primary = primary->second;
    // Fixture conversion ONLY. This is not the game's builder.
    // For every fallback candidate, find the original transformed
    // pattern key with matching rule/rotation/flip identity.
    for (const auto& [offset, dictionary] : prototype.dictionaries)
    {
        if (offset == DICTIONARY_PRIMARY) continue;
        for (const auto& [fallbackKey, candidates] : dictionary)
        {
            for (const auto& candidate : candidates)
            {
                for (const auto& [primaryKey, originals] : out.primary)
                {
                    auto match = find_if(originals.begin(), originals.end(),
                        [&](const TemplateCandidate& original)
                        {
                            return original.ruleIndex == candidate.ruleIndex &&
                                original.quarterTurns == candidate.quarterTurns &&
                                original.flipX == candidate.flipX &&
                                original.flipY == candidate.flipY;
                        });
                    if (match != originals.end())
                    {
                        auto& refs = out.fallbackReferences[offset][fallbackKey];
                        if (find(refs.begin(), refs.end(), primaryKey) == refs.end())
                            refs.push_back(primaryKey);
                        break;
                    }
                }
            }
        }
    }
    return out;
}

CandidateList resolveGameReferences(const vector<TemplateRule>& rules,
    const GameReferenceIndexes& indexes, int offset,
    const string& key, const SmartPattern& actual)
{
    CandidateList result;
    if (offset == DICTIONARY_PRIMARY)
    {
        auto it = indexes.primary.find(key);
        if (it == indexes.primary.end()) return result;
        for (const auto& candidate : it->second)
            if (validateCandidate(rules, candidate, actual))
                result.push_back(candidate);
        return result;
    }
    auto dictionary = indexes.fallbackReferences.find(offset);
    if (dictionary == indexes.fallbackReferences.end()) return result;
    auto references = dictionary->second.find(key);
    if (references == dictionary->second.end()) return result;
    for (const string& primaryKey : references->second)
    {
        auto entry = indexes.primary.find(primaryKey);
        if (entry == indexes.primary.end()) continue;
        for (const auto& candidate : entry->second)
            if (validateCandidate(rules, candidate, actual))
                result.push_back(candidate);
    }
    return result;
}

// ============================================================
// REFERENCE-BACKED GAME LOOKUP ADAPTER
//
// Unlike the earlier prototype's fallback CandidateList maps,
// this searches string-reference lists and resolves them through
// the primary dictionary. It preserves the order of the exported
// FUN_1403b9000 stage/transform loops. It is an opt-in adapter;
// unknown game dictionary population remains deliberately absent.
// ============================================================

GameLookupResult findReferenceBackedGameCandidates(
    const vector<TemplateRule>& rules,
    const GameReferenceIndexes& indexes,
    const SmartPattern& actual,
    const GameLookupOptions& options = {})
{
    GameLookupResult result;
    auto probe = [&](int offset, const string& key, int transform, bool fallback) {
        ++result.attemptedProbes;
        CandidateList found = resolveGameReferences(rules, indexes, offset, key, actual);
        if (found.empty()) return false;
        result.match.candidates = std::move(found);
        result.match.dictionaryOffset = offset;
        result.match.stage = getStageName(offset);
        result.transformIndex = transform;
        result.usedFallback = fallback;
        return true;
        };
    if (probe(DICTIONARY_PRIMARY, actual.toString(), -1, false)) return result;
    if (options.suppressFallback) return result;
    const int count = options.extendedFallback ? 7 : 4;
    for (int stage = 0; stage < count; ++stage)
    {
        const int offset = DICTIONARY_LOOKUP_ORDER[stage];
        for (int transform = -1; transform < count - 1; ++transform)
        {
            auto key = gameTransformKey(actual, transform, options.suffixConstant);
            if (key && !key->empty() && probe(offset, *key, transform, true))
                return result;
        }
    }
    return result;
}

// Data-driven verification of what the exports establish. A future
// verified builder can populate these offsets without modifying the
// lookup engine or introducing fabricated suffix constants.
struct DictionaryEvidence
{
    int offset;
    const char* stage;
    bool lookupConfirmed;
    bool constructionConfirmed;
};
constexpr array<DictionaryEvidence, 7> GAME_DICTIONARY_EVIDENCE{ {
    { 0x38, "primary exact", true, true },
    { 0x40, "connected", true, false },
    { 0x50, "occupancy", true, false },
    { 0x60, "connected occupancy", true, false },
    { 0x48, "extended 0x48", true, false },
    { 0x58, "extended 0x58", true, false },
    { 0x68, "extended 0x68", true, false },
} };

void printDictionaryEvidence()
{
    cout << "\n=== DICTIONARY EVIDENCE / LIMITATIONS ===\n";
    cout << "Primary insertion: FUN_1401b5860 -> FUN_1403bbe10 -> FUN_1403b6f70\n";
    cout << "FUN_1403b6f70 body: not exported; fallback builder unverified\n";
    cout << "FUN_1403bae60 body: not exported; post-load behavior unverified\n";
    for (const auto& entry : GAME_DICTIONARY_EVIDENCE)
    {
        cout << "0x" << hex << entry.offset << dec << " | " << entry.stage
            << " | lookup=" << (entry.lookupConfirmed ? "confirmed" : "unknown")
            << " | builder=" << (entry.constructionConfirmed ? "confirmed" : "unknown") << '\n';
    }
    cout << "Reference-backed adapter available; runtime game parity unverified\n";
}

// ============================================================
// FUN_1403b7f80 CONTROLLER RECONSTRUCTION
//
// Confirmed from the supplied Ghidra decompilation:
//   - A result cache is consulted before searching.
//   - Rotation is attempted in 90-degree steps (up to four).
//   - A second outer pass invokes FUN_1403b7df0 when enabled.
//   - Matching attempts use different flags and stop on success.
//
// The original FUN_1403b9000 flag semantics and the four-byte
// DAT_140781f6c value are not yet fully established. Consequently
// the dictionary matcher below is a prototype adapter, NOT a claim
// of byte-for-byte parity with Geometry Dash.
// ============================================================

struct ControllerOptions
{
    bool allowRotation = true;       // original object offset +0x82
    bool enableSecondPass = false;  // original object offset +0x83
    bool enableVariantA = true;     // +0x80; semantics provisional
    bool enableVariantB = true;     // +0x81; semantics provisional
    optional<string> suffixConstant; // DAT_140781f6c; must be observed
};

struct ControllerResult
{
    MatchResult match;
    SmartPattern matchedPattern;
    int quarterTurns = 0;
    int pass = 0;
    int attempts = 0;
    bool fromCache = false;
    bool suffixUnavailable = false;
    bool found = false;
};

// FUN_1403b7df0: when nonempty, the decompiled function takes the
// first min(5, length) bytes and appends four bytes from DAT_140781f6c.
// It returns an empty string if this equals the original input.
optional<string> makeSecondPassPattern(const string& input,
    const optional<string>& suffix)
{
    if (!suffix || suffix->size() != 4) return nullopt;
    if (input.empty()) return string{};
    string result = input.substr(0, min<size_t>(5, input.size())) + *suffix;
    if (result == input) result.clear();
    return result;
}

class SmartTemplateController
{
public:
    ControllerResult lookup(const vector<TemplateRule>& rules,
        const TemplateIndexes& indexes,
        const SmartPattern& original,
        const ControllerOptions& options = {})
    {
        const string cacheKey = original.toString() + "|" +
            to_string(options.allowRotation) + "|" +
            to_string(options.enableSecondPass) + "|" +
            to_string(options.enableVariantA) + "|" +
            to_string(options.enableVariantB) + "|" +
            (options.suffixConstant ? *options.suffixConstant : "<unknown>");
        auto found = cache.find(cacheKey);
        if (found != cache.end())
        {
            ControllerResult result = found->second;
            result.fromCache = true;
            return result;
        }

        ControllerResult result;
        result.matchedPattern = original;
        const int passes = options.enableSecondPass ? 2 : 1;
        const int rotations = options.allowRotation ? 4 : 1;
        for (int pass = 0; pass < passes; ++pass)
        {
            SmartPattern passPattern = original;
            if (pass == 1)
            {
                auto transformed = makeSecondPassPattern(original.toString(),
                    options.suffixConstant);
                if (!transformed)
                {
                    result.suffixUnavailable = true;
                    break;
                }
                if (transformed->size() != PATTERN_SIZE)
                    continue;
                passPattern = SmartPattern(*transformed);
            }

            for (int variant = 0; variant < 2; ++variant)
            {
                // The decompiled controller has an inner option loop,
                // but the meaning of its flags is not fully resolved.
                // Do not manufacture extra transforms here.
                if (variant == 1 && !options.enableVariantA && !options.enableVariantB)
                    continue;
                for (int rotation = 0; rotation < rotations; ++rotation)
                {
                    SmartPattern rotated = rotatePattern(passPattern, rotation);
                    ++result.attempts;
                    GameLookupOptions gameOptions;
                    gameOptions.extendedFallback = options.enableVariantB;
                    gameOptions.suppressFallback = false;
                    gameOptions.suffixConstant = options.suffixConstant;
                    MatchResult match = findGameTemplateCandidates(
                        rules, indexes, rotated, gameOptions).match;
                    if (!match.candidates.empty())
                    {
                        result.found = true;
                        result.match = std::move(match);
                        result.matchedPattern = rotated;
                        result.quarterTurns = rotation;
                        result.pass = pass;
                        cache.emplace(cacheKey, result);
                        return result;
                    }
                }
            }
        }
        cache.emplace(cacheKey, result);
        return result;
    }

    void clearCache() { cache.clear(); }
    size_t cacheSize() const { return cache.size(); }

private:
    map<string, ControllerResult> cache;
};

// ============================================================
// WEIGHTED SELECTION
// ============================================================

int chooseWeightedCandidate(
    const CandidateList& candidates,
    mt19937& rng
)
{
    uint64_t totalWeight = 0;

    for (const TemplateCandidate& candidate :
        candidates)
    {
        totalWeight +=
            static_cast<uint64_t>(
                max(0, candidate.weight)
                );
    }

    if (totalWeight == 0)
    {
        return -1;
    }

    uniform_int_distribution<uint64_t> distribution(
        1,
        totalWeight
    );

    uint64_t roll = distribution(rng);

    for (size_t i = 0;
        i < candidates.size();
        ++i)
    {
        uint64_t weight =
            static_cast<uint64_t>(
                max(0, candidates[i].weight)
                );

        if (roll <= weight)
        {
            return static_cast<int>(i);
        }

        roll -= weight;
    }

    return -1;
}

// ============================================================
// DEBUG: PRINT PATTERN GRID
// ============================================================

void printPatternGrid(
    const SmartPattern& pattern
)
{
    cout << "    "
        << pattern[7] << " "
        << pattern[8] << " "
        << pattern[6] << '\n';

    cout << "    "
        << pattern[3] << " "
        << pattern[0] << " "
        << pattern[4] << '\n';

    cout << "    "
        << pattern[2] << " "
        << pattern[1] << " "
        << pattern[5] << '\n';
}

// ============================================================
// DEBUG: PRINT FORBIDDEN GRID
// ============================================================

void printForbiddenGrid(
    const ForbiddenMask& mask
)
{
    auto display = [&](int index) -> char
        {
            return mask[index] ? 'X' : '.';
        };

    cout << "    "
        << display(7) << " "
        << display(8) << " "
        << display(6) << '\n';

    cout << "    "
        << display(3) << " "
        << display(0) << " "
        << display(4) << '\n';

    cout << "    "
        << display(2) << " "
        << display(1) << " "
        << display(5) << '\n';
}

// ============================================================
// DEBUG: PRINT CANDIDATE
// ============================================================

void printCandidate(
    const TemplateCandidate& candidate,
    const vector<TemplateRule>& rules
)
{
    if (candidate.ruleIndex >= rules.size())
    {
        cout << "Invalid candidate\n";
        return;
    }

    cout << "Template: "
        << rules[candidate.ruleIndex].name
        << '\n';

    cout << "Rotation: "
        << candidate.quarterTurns * 90
        << " degrees\n";

    cout << "Flip X: "
        << candidate.flipX
        << '\n';

    cout << "Flip Y: "
        << candidate.flipY
        << '\n';

    cout << "Weight: "
        << candidate.weight
        << '\n';
}

// ============================================================
// DEBUG: DICTIONARY STATISTICS
// ============================================================

void printDictionaryStatistics(
    const TemplateIndexes& indexes
)
{
    cout << "\n=== DICTIONARY STATISTICS ===\n";

    for (int offset : DICTIONARY_LOOKUP_ORDER)
    {
        auto iterator =
            indexes.dictionaries.find(offset);

        size_t keyCount = 0;
        size_t candidateCount = 0;

        if (iterator != indexes.dictionaries.end())
        {
            keyCount = iterator->second.size();

            for (const auto& entry : iterator->second)
            {
                candidateCount += entry.second.size();
            }
        }

        cout << "0x"
            << hex << uppercase << offset
            << dec << nouppercase
            << " | "
            << setw(30) << left
            << getStageName(offset)
            << " | Keys: "
            << keyCount
            << " | Candidates: "
            << candidateCount
            << '\n';
    }
}

// ============================================================
// NEW: DETAILED LOOKUP TRACE
//
// Prints every lookup stage and its generated key.
//
// This is useful for finding out exactly why a particular
// fallback stage was selected.
//
// ============================================================

void traceTemplateLookup(
    const vector<TemplateRule>& rules,
    const TemplateIndexes& indexes,
    const SmartPattern& actual
)
{
    cout << "\n=== LOOKUP TRACE ===\n";

    cout << "Actual pattern: "
        << actual.toString()
        << "\n\n";

    for (int offset : DICTIONARY_LOOKUP_ORDER)
    {
        cout << "Stage 0x"
            << hex << uppercase << offset
            << dec << nouppercase
            << " - "
            << getStageName(offset)
            << '\n';

        OptionalPattern key =
            makeLookupKey(offset, actual);

        if (!key.available)
        {
            cout << "  Status: Not implemented\n\n";
            continue;
        }

        cout << "  Lookup key: "
            << key.pattern.toString()
            << '\n';

        auto dictionary =
            indexes.dictionaries.find(offset);

        if (dictionary == indexes.dictionaries.end())
        {
            cout << "  Status: Dictionary missing\n\n";
            continue;
        }

        auto entry =
            dictionary->second.find(
                key.pattern.toString()
            );

        if (entry == dictionary->second.end())
        {
            cout << "  Status: Key not found\n\n";
            continue;
        }

        cout << "  Raw candidates: "
            << entry->second.size()
            << '\n';

        size_t accepted = 0;
        size_t rejected = 0;

        for (const TemplateCandidate& candidate :
            entry->second)
        {
            if (validateCandidate(
                rules,
                candidate,
                actual))
            {
                ++accepted;
            }
            else
            {
                ++rejected;
            }
        }

        cout << "  Accepted: "
            << accepted
            << '\n';

        cout << "  Forbidden rejected: "
            << rejected
            << '\n';

        cout << "  Status: "
            << (accepted > 0
                ? "MATCH AVAILABLE"
                : "NO VALID CANDIDATES")
            << "\n\n";
    }

    MatchResult result =
        findTemplateCandidates(
            rules,
            indexes,
            actual
        );

    cout << "Final selected stage: "
        << result.stage
        << '\n';

    cout << "Final candidate count: "
        << result.candidates.size()
        << '\n';
}

// ============================================================
// TEST FRAMEWORK
// ============================================================

int testsPassed = 0;
int testsFailed = 0;

void check(
    bool condition,
    const string& name
)
{
    if (condition)
    {
        ++testsPassed;

        cout << "[PASS] "
            << name
            << '\n';
    }
    else
    {
        ++testsFailed;

        cout << "[FAIL] "
            << name
            << '\n';
    }
}

// ============================================================
// TEST HELPERS
// ============================================================

TemplateRule makeRule(
    const string& name,
    const string& pattern,
    int weight = 1
)
{
    TemplateRule rule;

    rule.name = name;
    rule.pattern = SmartPattern(pattern);
    rule.weight = weight;

    return rule;
}

void disableTransformations(
    TemplateRule& rule
)
{
    rule.allowRotation = false;
    rule.allowFlipX = false;
    rule.allowFlipY = false;
}

// ============================================================
// AUTOMATED TESTS
// ============================================================

void runAutomatedTests()
{
    cout << "=== AUTOMATED TESTS ===\n\n";

    SmartPattern original("012345678");

    // ========================================================
    // OCCUPANCY
    // ========================================================

    check(
        simplifyOccupancy(
            SmartPattern("123456789")
        ).toString() == "111111111",
        "Occupancy simplification"
    );

    // ========================================================
    // FLIPS
    // ========================================================

    check(
        flipPattern(
            flipPattern(
                original,
                true,
                false
            ),
            true,
            false
        ) == original,
        "Horizontal flip twice"
    );

    check(
        flipPattern(
            flipPattern(
                original,
                false,
                true
            ),
            false,
            true
        ) == original,
        "Vertical flip twice"
    );

    check(
        flipPattern(
            flipPattern(
                original,
                true,
                true
            ),
            true,
            true
        ) == original,
        "Both flips twice"
    );

    check(
        flipCharacter('2', true, false) == '3',
        "Character X flip"
    );

    check(
        flipCharacter('2', false, true) == '4',
        "Character Y flip"
    );

    // ========================================================
    // CHARACTER ROTATIONS
    // ========================================================

    check(
        rotateCharacter('2', 1) == '3',
        "Character 90-degree rotation"
    );

    check(
        rotateCharacter('2', 2) == '5',
        "Character 180-degree rotation"
    );

    check(
        rotateCharacter('2', 3) == '4',
        "Character 270-degree rotation"
    );

    check(
        rotateCharacter('2', 4) == '2',
        "Character 360-degree restoration"
    );

    check(
        rotateCharacter('6', 1) == 'G',
        "Complex character rotation"
    );

    check(
        rotateCharacter('6', 4) == '6',
        "Complex character full rotation"
    );

    // ========================================================
    // PATTERN ROTATIONS
    // ========================================================

    check(
        rotatePattern(
            original,
            4
        ) == original,
        "Full 360-degree pattern rotation"
    );

    check(
        rotatePattern(
            rotatePattern(
                original,
                1
            ),
            3
        ) == original,
        "90 + 270-degree pattern rotation"
    );

    // ========================================================
    // FORBIDDEN CELLS
    // ========================================================

    ForbiddenMask forbidden{};

    forbidden[1] = true;

    check(
        passesForbiddenCheck(
            forbidden,
            SmartPattern("100000000")
        ),
        "Forbidden cell empty"
    );

    check(
        !passesForbiddenCheck(
            forbidden,
            SmartPattern("120000000")
        ),
        "Forbidden cell occupied"
    );

    check(
        transformForbiddenMask(
            forbidden,
            false,
            false,
            1
        )[3],
        "Forbidden mask rotates clockwise"
    );

    // ========================================================
    // BASIC MATCHING
    // ========================================================

    TemplateRule validRule =
        makeRule(
            "Valid Template",
            "120000000"
        );

    disableTransformations(validRule);

    vector<TemplateRule> validRules{
        validRule
    };

    TemplateIndexes validIndexes =
        buildTemplateIndexes(validRules);

    MatchResult validMatch =
        findTemplateCandidates(
            validRules,
            validIndexes,
            SmartPattern("120000000")
        );

    check(
        validMatch.candidates.size() == 1,
        "Valid template accepted"
    );

    validRules[0].forbidden[1] = true;

    validIndexes =
        buildTemplateIndexes(validRules);

    MatchResult forbiddenMatch =
        findTemplateCandidates(
            validRules,
            validIndexes,
            SmartPattern("120000000")
        );

    check(
        forbiddenMatch.candidates.empty(),
        "Occupied forbidden cell rejects template"
    );

    // ========================================================
    // WEIGHTED SELECTION
    // ========================================================

    CandidateList weightedCandidates(2);

    weightedCandidates[0].weight = 1;
    weightedCandidates[1].weight = 10;

    mt19937 rng(12345);

    int selected =
        chooseWeightedCandidate(
            weightedCandidates,
            rng
        );

    check(
        selected >= 0 && selected < 2,
        "Weighted candidate selection"
    );

    check(
        chooseWeightedCandidate(
            {},
            rng
        ) == -1,
        "Empty candidate list handled"
    );

    // ========================================================
    // DICTIONARY ORDER
    // ========================================================

    check(
        DICTIONARY_LOOKUP_ORDER ==
        array<int, 7>{{
                0x38,
                    0x40,
                    0x50,
                    0x60,
                    0x48,
                    0x58,
                    0x68
            }},
        "Dictionary lookup order"
    );

    // ========================================================
    // EXACT PRIORITY
    // ========================================================

    TemplateRule exact =
        makeRule(
            "Exact",
            "120000000"
        );

    TemplateRule general =
        makeRule(
            "General",
            "130000000"
        );

    disableTransformations(exact);
    disableTransformations(general);

    vector<TemplateRule> priorityRules{
        exact,
        general
    };

    TemplateIndexes priorityIndexes =
        buildTemplateIndexes(priorityRules);

    MatchResult priorityMatch =
        findTemplateCandidates(
            priorityRules,
            priorityIndexes,
            SmartPattern("120000000")
        );

    check(
        priorityMatch.stage == "exact" &&
        priorityMatch.candidates.size() == 1 &&
        priorityMatch.candidates[0].ruleIndex == 0,
        "Exact match takes priority"
    );

    // ========================================================
    // CONNECTED SIMPLIFICATION
    // ========================================================

    check(
        simplifyConnected(
            SmartPattern("012000000")
        ).pattern.toString() == "010000000",
        "Connected simplification removes incompatible neighbor"
    );

    check(
        simplifyConnected(
            SmartPattern("000000000")
        ).pattern.toString() == "000000000",
        "Connected simplification preserves empty pattern"
    );

    // ========================================================
    // CONNECTED FALLBACK
    // ========================================================

    TemplateRule connectedRule =
        makeRule(
            "Connected",
            "012000000"
        );

    disableTransformations(connectedRule);

    vector<TemplateRule> connectedRules{
        connectedRule
    };

    TemplateIndexes connectedIndexes =
        buildTemplateIndexes(connectedRules);

    MatchResult connectedMatch =
        findTemplateCandidates(
            connectedRules,
            connectedIndexes,
            SmartPattern("013000000")
        );

    check(
        connectedMatch.stage == "connected fallback" &&
        connectedMatch.candidates.size() == 1,
        "Connected fallback matches simplified patterns"
    );

    // ========================================================
    // PREVIOUS FAILURE REGRESSION
    //
    // Both become 110000000.
    //
    // ========================================================

    SmartPattern previousTemplate("160000000");
    SmartPattern previousActual("170000000");

    check(
        simplifyConnected(
            previousTemplate
        ).pattern ==
        simplifyConnected(
            previousActual
        ).pattern,
        "Previous connected fallback collision confirmed"
    );

    TemplateRule previousRule =
        makeRule(
            "Connected Priority",
            "160000000"
        );

    disableTransformations(previousRule);

    vector<TemplateRule> previousRules{
        previousRule
    };

    TemplateIndexes previousIndexes =
        buildTemplateIndexes(previousRules);

    MatchResult previousMatch =
        findTemplateCandidates(
            previousRules,
            previousIndexes,
            previousActual
        );

    check(
        previousMatch.stage == "connected fallback" &&
        previousMatch.dictionaryOffset == 0x40,
        "Connected fallback takes priority over occupancy"
    );

    // ========================================================
    // SECOND PREVIOUS FAILURE REGRESSION
    //
    // Both become 100100000.
    //
    // ========================================================

    SmartPattern oldOccupancyTemplate("100600000");
    SmartPattern oldOccupancyActual("100700000");

    check(
        simplifyConnected(
            oldOccupancyTemplate
        ).pattern ==
        simplifyConnected(
            oldOccupancyActual
        ).pattern,
        "Position-3 collision confirmed"
    );

    check(
        simplifyConnected(
            oldOccupancyTemplate
        ).pattern.toString() == "100100000",
        "Position-3 character 6 normalizes to 1"
    );

    check(
        simplifyConnected(
            oldOccupancyActual
        ).pattern.toString() == "100100000",
        "Position-3 character 7 normalizes to 1"
    );

    // ========================================================
    // NEW OCCUPANCY-ONLY TEST
    //
    // Template: 160100000
    // Actual:   170100000
    //
    // Connected:
    //     160100000
    //     170100000
    //
    // Occupancy:
    //     110100000
    //     110100000
    //
    // Position 3 contains '1'.
    //
    // This prevents the final special-case normalization
    // from changing position 1.
    //
    // ========================================================

    SmartPattern occupancyTemplate("160100000");
    SmartPattern occupancyActual("170100000");

    SmartPattern connectedTemplate =
        simplifyConnected(
            occupancyTemplate
        ).pattern;

    SmartPattern connectedActual =
        simplifyConnected(
            occupancyActual
        ).pattern;

    SmartPattern simplifiedTemplate =
        simplifyOccupancy(
            occupancyTemplate
        );

    SmartPattern simplifiedActual =
        simplifyOccupancy(
            occupancyActual
        );

    check(
        connectedTemplate.toString() == "160100000",
        "Connected preserves occupancy template"
    );

    check(
        connectedActual.toString() == "170100000",
        "Connected preserves occupancy actual"
    );

    check(
        connectedTemplate != connectedActual,
        "Occupancy patterns remain distinct after connected simplification"
    );

    check(
        simplifiedTemplate.toString() == "110100000",
        "Occupancy template key is correct"
    );

    check(
        simplifiedActual.toString() == "110100000",
        "Occupancy actual key is correct"
    );

    check(
        simplifiedTemplate == simplifiedActual,
        "Occupancy patterns become equal"
    );

    TemplateRule occupancyRule =
        makeRule(
            "Occupancy",
            occupancyTemplate.toString()
        );

    disableTransformations(occupancyRule);

    vector<TemplateRule> occupancyRules{
        occupancyRule
    };

    TemplateIndexes occupancyIndexes =
        buildTemplateIndexes(occupancyRules);

    MatchResult occupancyMatch =
        findTemplateCandidates(
            occupancyRules,
            occupancyIndexes,
            occupancyActual
        );

    check(
        occupancyMatch.stage == "occupancy fallback" &&
        occupancyMatch.dictionaryOffset == 0x50 &&
        occupancyMatch.candidates.size() == 1,
        "Occupancy fallback matches generalized neighbors"
    );

    // ========================================================
    // CONNECTED + OCCUPANCY DICTIONARY
    // ========================================================

    auto combinedDictionary =
        occupancyIndexes.dictionaries.find(
            DICTIONARY_CONNECTED_OCCUPANCY
        );

    check(
        combinedDictionary !=
        occupancyIndexes.dictionaries.end() &&
        !combinedDictionary->second.empty(),
        "Connected occupancy dictionary constructed"
    );

    // ========================================================
    // FORBIDDEN FALLBACK
    // ========================================================

    TemplateRule blockedRule =
        makeRule(
            "Blocked",
            "160000000"
        );

    disableTransformations(blockedRule);

    blockedRule.forbidden[1] = true;

    vector<TemplateRule> blockedRules{
        blockedRule
    };

    TemplateIndexes blockedIndexes =
        buildTemplateIndexes(blockedRules);

    MatchResult blockedMatch =
        findTemplateCandidates(
            blockedRules,
            blockedIndexes,
            SmartPattern("170000000")
        );

    check(
        blockedMatch.candidates.empty(),
        "Forbidden cell rejects fallback match"
    );

    // ========================================================
    // FORBIDDEN MASK TRANSFORMATIONS
    // ========================================================

    check(
        transformForbiddenMask(
            transformForbiddenMask(
                forbidden,
                true,
                false,
                0
            ),
            true,
            false,
            0
        ) == forbidden,
        "Forbidden mask horizontal flip twice"
    );

    check(
        transformForbiddenMask(
            forbidden,
            false,
            false,
            4
        ) == forbidden,
        "Forbidden mask full rotation"
    );

    // ========================================================
    // WEIGHT EDGE CASES
    // ========================================================

    CandidateList zeroWeights(2);

    zeroWeights[0].weight = 0;
    zeroWeights[1].weight = 0;

    check(
        chooseWeightedCandidate(
            zeroWeights,
            rng
        ) == -1,
        "Zero-weight candidates rejected"
    );

    CandidateList negativeWeights(1);

    negativeWeights[0].weight = -10;

    check(
        chooseWeightedCandidate(
            negativeWeights,
            rng
        ) == -1,
        "Negative weights safely handled"
    );

    // ========================================================
    // SUFFIX FALLBACK
    // ========================================================

    check(
        !simplifySuffix(original).available,
        "Unverified suffix fallback disabled"
    );

    // ========================================================
    // PATTERN VALIDATION
    // ========================================================

    bool invalidPatternRejected = false;

    try
    {
        SmartPattern invalid("123");
    }
    catch (const invalid_argument&)
    {
        invalidPatternRejected = true;
    }

    check(
        invalidPatternRejected,
        "Invalid pattern length rejected"
    );

    // ========================================================
    // ADDITIONAL TRANSFORMATION TESTS
    // ========================================================

    check(
        rotatePattern(
            rotatePattern(original, 2),
            2
        ) == original,
        "Two 180-degree rotations restore pattern"
    );

    check(
        flipPattern(
            original,
            true,
            true
        ) ==
        rotatePattern(
            original,
            2
        ),
        "Double-axis flip equals 180-degree rotation"
    );

    check(
        rotateCharacter('6', 2) == 'C',
        "Complex 180-degree character rotation"
    );

    check(
        rotateCharacter('6', 3) == 'I',
        "Complex 270-degree character rotation"
    );

    // ========================================================
    // CENTER CHARACTER PRESERVATION
    // ========================================================

    check(
        simplifyOccupancy(
            SmartPattern("A23456789")
        )[0] == 'A',
        "Occupancy preserves center character"
    );

    // ========================================================
    // DICTIONARY STAGE PRIORITY
    // ========================================================

    check(
        DICTIONARY_LOOKUP_ORDER[0] == 0x38 &&
        DICTIONARY_LOOKUP_ORDER[1] == 0x40 &&
        DICTIONARY_LOOKUP_ORDER[2] == 0x50 &&
        DICTIONARY_LOOKUP_ORDER[3] == 0x60,
        "Implemented dictionary stages have correct priority"
    );

    // ========================================================
    // EXACT MATCH SHOULD OVERRIDE FALLBACK
    // ========================================================

    TemplateRule exactOccupancy =
        makeRule(
            "Exact Occupancy",
            "170100000"
        );

    disableTransformations(exactOccupancy);

    vector<TemplateRule> exactOccupancyRules{
        occupancyRule,
        exactOccupancy
    };

    TemplateIndexes exactOccupancyIndexes =
        buildTemplateIndexes(exactOccupancyRules);

    MatchResult exactOccupancyMatch =
        findTemplateCandidates(
            exactOccupancyRules,
            exactOccupancyIndexes,
            SmartPattern("170100000")
        );

    check(
        exactOccupancyMatch.stage == "exact" &&
        exactOccupancyMatch.candidates.size() == 1 &&
        exactOccupancyMatch.candidates[0].ruleIndex == 1,
        "Exact match overrides occupancy fallback"
    );

    // ========================================================
    // FORBIDDEN CELL ON AN EXACT MATCH
    // ========================================================

    exactOccupancyRules[1].forbidden[1] = true;

    exactOccupancyIndexes =
        buildTemplateIndexes(exactOccupancyRules);

    MatchResult rejectedExact =
        findTemplateCandidates(
            exactOccupancyRules,
            exactOccupancyIndexes,
            SmartPattern("170100000")
        );

    check(
        rejectedExact.stage == "occupancy fallback" &&
        rejectedExact.candidates.size() == 1 &&
        rejectedExact.candidates[0].ruleIndex == 0,
        "Rejected exact match continues to occupancy fallback"
    );

    // ========================================================
    // SUMMARY
    // ========================================================

    cout << "\n========================\n";

    cout << "Tests passed: "
        << testsPassed
        << '\n';

    cout << "Tests failed: "
        << testsFailed
        << '\n';

    cout << "========================\n";
}

// ============================================================
// PATTERN TRANSFORMATION DEMONSTRATION
// ============================================================

void demonstrateTransformations()
{
    cout << "\n=== PATTERN TRANSFORMATIONS ===\n\n";

    SmartPattern original("012345678");

    cout << "Original: "
        << original.toString()
        << '\n';

    cout << "Flip X:   "
        << flipPattern(
            original,
            true,
            false
        ).toString()
        << '\n';

    cout << "Flip Y:   "
        << flipPattern(
            original,
            false,
            true
        ).toString()
        << '\n';

    cout << "Flip XY:  "
        << flipPattern(
            original,
            true,
            true
        ).toString()
        << '\n';

    for (int turns = 1;
        turns <= 4;
        ++turns)
    {
        cout << "Rotate "
            << turns * 90
            << ": "
            << rotatePattern(
                original,
                turns
            ).toString()
            << '\n';
    }
}

// ============================================================
// CHARACTER ROTATION DEMONSTRATION
// ============================================================

void demonstrateCharacterRotations()
{
    cout << "\n=== CHARACTER ROTATIONS ===\n\n";

    for (char character : CHARACTER_SET)
    {
        cout << character;

        cout << " | 90: "
            << rotateCharacter(character, 1);

        cout << " | 180: "
            << rotateCharacter(character, 2);

        cout << " | 270: "
            << rotateCharacter(character, 3);

        cout << '\n';
    }
}

// ============================================================
// CONNECTED SIMPLIFICATION DEMONSTRATION
// ============================================================

void demonstrateConnectedSimplification()
{
    cout << "\n=== CONNECTED SIMPLIFICATION ===\n\n";

    const vector<string> examples
    {
        "012000000",
        "013000000",
        "123456789",
        "160000000",
        "170000000",
        "100600000",
        "100700000",
        "160100000",
        "170100000",
        "000000000"
    };

    for (const string& value : examples)
    {
        SmartPattern original(value);

        SimplificationResult connected =
            simplifyConnected(original);

        cout << "Original:  "
            << original.toString()
            << '\n';

        cout << "Connected: "
            << connected.pattern.toString()
            << '\n';

        cout << "Occupancy: "
            << simplifyOccupancy(
                original
            ).toString()
            << '\n';

        cout << "Changed:   "
            << connected.changed
            << "\n\n";
    }
}

// ============================================================
// FALLBACK PRIORITY DEMONSTRATION
// ============================================================

void demonstrateFallbackPriority()
{
    cout << "\n=== FALLBACK PRIORITY DEMONSTRATION ===\n\n";

    auto demonstrate = [](
        const string& templatePattern,
        const string& actualPattern
        )
        {
            TemplateRule rule =
                makeRule(
                    "Fallback Example",
                    templatePattern
                );

            disableTransformations(rule);

            vector<TemplateRule> rules{
                rule
            };

            TemplateIndexes indexes =
                buildTemplateIndexes(rules);

            MatchResult result =
                findTemplateCandidates(
                    rules,
                    indexes,
                    SmartPattern(actualPattern)
                );

            cout << "Template: "
                << templatePattern
                << '\n';

            cout << "Actual:   "
                << actualPattern
                << '\n';

            cout << "Stage:    "
                << result.stage
                << '\n';

            if (result.dictionaryOffset >= 0)
            {
                cout << "Offset:   0x"
                    << hex << uppercase
                    << result.dictionaryOffset
                    << dec << nouppercase
                    << '\n';
            }

            cout << "Candidates: "
                << result.candidates.size()
                << "\n\n";
        };

    demonstrate(
        "160000000",
        "170000000"
    );

    demonstrate(
        "100600000",
        "100700000"
    );

    demonstrate(
        "160100000",
        "170100000"
    );
}

// ============================================================
// TEMPLATE DEMONSTRATION
// ============================================================

void demonstrateTemplateMatching()
{
    cout << "\n=== TEMPLATE DEMONSTRATION ===\n\n";

    TemplateRule example =
        makeRule(
            "Example Block",
            "000000000",
            10
        );

    vector<TemplateRule> rules{
        example
    };

    TemplateIndexes indexes =
        buildTemplateIndexes(rules);

    SmartPattern actual("000000000");

    MatchResult match =
        findTemplateCandidates(
            rules,
            indexes,
            actual
        );

    cout << "Actual pattern: "
        << actual.toString()
        << '\n';

    cout << "Matching stage: "
        << match.stage
        << '\n';

    cout << "Candidates found: "
        << match.candidates.size()
        << '\n';

    mt19937 rng(random_device{}());

    int selected =
        chooseWeightedCandidate(
            match.candidates,
            rng
        );

    if (selected >= 0)
    {
        cout << '\n';

        printCandidate(
            match.candidates[selected],
            rules
        );
    }
    else
    {
        cout << "No candidate selected.\n";
    }

    printDictionaryStatistics(indexes);
}

// ============================================================
// FORBIDDEN CELL DEMONSTRATION
// ============================================================

void demonstrateForbiddenCells()
{
    cout << "\n=== FORBIDDEN CELL DEMONSTRATION ===\n\n";

    TemplateRule rule =
        makeRule(
            "Forbidden Test",
            "100000000"
        );

    disableTransformations(rule);

    rule.forbidden[1] = true;
    rule.forbidden[4] = true;

    cout << "Template pattern:\n";

    printPatternGrid(rule.pattern);

    cout << "\nForbidden positions:\n";

    printForbiddenGrid(rule.forbidden);

    SmartPattern valid("100000000");
    SmartPattern invalid("120000000");

    cout << "\nValid neighborhood:\n";

    printPatternGrid(valid);

    cout << "Accepted: "
        << passesForbiddenCheck(
            rule.forbidden,
            valid
        )
        << '\n';

    cout << "\nInvalid neighborhood:\n";

    printPatternGrid(invalid);

    cout << "Accepted: "
        << passesForbiddenCheck(
            rule.forbidden,
            invalid
        )
        << '\n';
}

// ============================================================
// NEW: LOOKUP TRACE DEMONSTRATION
// ============================================================

void demonstrateLookupTrace()
{
    if (!ENABLE_LOOKUP_TRACE)
    {
        return;
    }

    cout << "\n=== FALLBACK LOOKUP TRACE DEMONSTRATION ===\n";

    TemplateRule rule =
        makeRule(
            "Occupancy Trace",
            "160100000"
        );

    disableTransformations(rule);

    vector<TemplateRule> rules{
        rule
    };

    TemplateIndexes indexes =
        buildTemplateIndexes(rules);

    SmartPattern actual("170100000");

    traceTemplateLookup(
        rules,
        indexes,
        actual
    );
}

// ============================================================
// RECONSTRUCTION STATUS
// ============================================================

void printReconstructionStatus()
{
    cout << "\n=== RECONSTRUCTION STATUS ===\n\n";

    cout << "[IMPLEMENTED / PROTOTYPE]\n";

    cout << "Pattern storage\n";
    cout << "Character rotation\n";
    cout << "Pattern rotation\n";
    cout << "Horizontal and vertical flipping\n";
    cout << "Occupancy simplification\n";
    cout << "Connected simplification\n";
    cout << "Forbidden-cell validation\n";
    cout << "Weighted selection\n";
    cout << "Dictionary construction\n";
    cout << "Multi-stage fallback lookup\n";
    cout << "Fallback priority regression tests\n";
    cout << "Detailed dictionary lookup tracing\n";
    cout << "FUN_1403b7f80 controller flow prototype (cache, rotation, second pass)\n";

    cout << "\n[DICTIONARY STAGES]\n";

    for (int offset : DICTIONARY_LOOKUP_ORDER)
    {
        cout << "0x"
            << hex << uppercase << offset
            << dec << nouppercase
            << " - "
            << getStageName(offset)
            << '\n';
    }

    cout << "\n[STILL REQUIRES VERIFICATION]\n";

    cout << "Exact original dictionary construction\n";
    cout << "Exact original pattern rotation ordering\n";
    cout << "Full FUN_1403b7f80 matching controller (prototype implemented; exact flags unverified)\n";
    cout << "Full FUN_1403b7540 behavior\n";
    cout << "FUN_1403b7df0 suffix constant and in-game validation\n";
    cout << "DAT_140781f6c constant bytes\n";
    cout << "Fallback dictionaries 0x48, 0x58, 0x68\n";
    cout << "Original game's weighted-selection details\n";
    cout << "Runtime integration with Geometry Dash\n";
}


// ============================================================
// ADDITIONAL COMPLETE STANDALONE WORKFLOWS
//
// These tools extend the reconstruction without claiming that
// unverified Geometry Dash internals are already known.
// ============================================================

struct FixtureCase
{
    string label;
    string function;
    string input;
    string expected;
};

string trimText(string value)
{
    auto notSpace = [](unsigned char c) { return !isspace(c); };
    value.erase(value.begin(), find_if(value.begin(), value.end(), notSpace));
    value.erase(find_if(value.rbegin(), value.rend(), notSpace).base(), value.end());
    return value;
}

vector<string> splitText(const string& text, char separator)
{
    vector<string> result;
    string part;
    istringstream input(text);
    while (getline(input, part, separator)) result.push_back(trimText(part));
    return result;
}

bool validPatternCharacters(const string& value)
{
    if (value.size() != PATTERN_SIZE) return false;
    for (char c : value)
        if (c != '0' && c != '1' && CHARACTER_SET.find(c) == string::npos)
            return false;
    return true;
}

optional<SmartPattern> evaluateFixture(const FixtureCase& fixture)
{
    if (!validPatternCharacters(fixture.input)) return nullopt;
    SmartPattern pattern(fixture.input);
    if (fixture.function == "occupancy" || fixture.function == "1403b7ce0")
        return simplifyOccupancy(pattern);
    if (fixture.function == "connected" || fixture.function == "1403b7540")
        return simplifyConnected(pattern).pattern;
    if (fixture.function == "flip-x") return flipPattern(pattern, true, false);
    if (fixture.function == "flip-y") return flipPattern(pattern, false, true);
    if (fixture.function == "rotate-90") return rotatePattern(pattern, 1);
    if (fixture.function == "rotate-180") return rotatePattern(pattern, 2);
    if (fixture.function == "rotate-270") return rotatePattern(pattern, 3);
    return nullopt;
}

// Pipe-delimited fixture format:
//   label|function|input|expected
//   gd-example|connected|160100000|160100000
// Expected values MUST be observed independently from Geometry Dash
// if they are to count as genuine differential tests.
int runFixtureFile(const string& filename)
{
    ifstream input(filename);
    if (!input)
    {
        cerr << "Cannot open fixture file: " << filename << '\n';
        return 2;
    }
    int passed = 0, failed = 0, skipped = 0;
    string line;
    size_t lineNumber = 0;
    cout << "\n=== EXTERNAL DIFFERENTIAL FIXTURES ===\n";
    while (getline(input, line))
    {
        ++lineNumber;
        line = trimText(line);
        if (line.empty() || line[0] == '#') continue;
        vector<string> fields = splitText(line, '|');
        if (fields.size() != 4 || !validPatternCharacters(fields[2]) ||
            !validPatternCharacters(fields[3]))
        {
            cerr << "[INVALID] fixture line " << lineNumber << '\n';
            ++failed;
            continue;
        }
        FixtureCase fixture{ fields[0], fields[1], fields[2], fields[3] };
        auto actual = evaluateFixture(fixture);
        if (!actual)
        {
            cout << "[SKIP] " << fixture.label << " (unknown function)\n";
            ++skipped;
            continue;
        }
        bool correct = actual->toString() == fixture.expected;
        cout << (correct ? "[PASS] " : "[FAIL] ") << fixture.label
            << " | function=" << fixture.function
            << " | input=" << fixture.input
            << " | expected=" << fixture.expected
            << " | actual=" << actual->toString() << '\n';
        if (correct) ++passed; else ++failed;
    }
    cout << "Fixtures: " << passed << " passed, " << failed
        << " failed, " << skipped << " skipped\n";
    return failed ? 1 : 0;
}

// User-editable rule database. Lines:
//   name|pattern|weight|rotations(0/1)|flipX(0/1)|flipY(0/1)|forbiddenIndices
//   Example|160100000|10|1|1|1|1,4
// The forbidden field can be empty. This is a standalone
// extension format, not Geometry Dash's native file format.
bool loadRuleFile(const string& filename, vector<TemplateRule>& rules)
{
    ifstream input(filename);
    if (!input) return false;
    vector<TemplateRule> loaded;
    string line;
    size_t lineNumber = 0;
    while (getline(input, line))
    {
        ++lineNumber;
        line = trimText(line);
        if (line.empty() || line[0] == '#') continue;
        auto fields = splitText(line, '|');
        if ((fields.size() != 7 && fields.size() != 8) || !validPatternCharacters(fields[1]))
        {
            cerr << "Invalid rule at line " << lineNumber << '\n';
            return false;
        }
        try
        {
            TemplateRule rule = makeRule(fields[0], fields[1], stoi(fields[2]));
            auto flag = [](const string& value) -> bool {
                if (value == "1") return true;
                if (value == "0") return false;
                throw invalid_argument("flag must be 0 or 1");
                };
            rule.allowRotation = flag(fields[3]);
            rule.allowFlipX = flag(fields[4]);
            rule.allowFlipY = flag(fields[5]);
            if (!fields[6].empty() && fields[6] != "-")
            {
                for (const auto& position : splitText(fields[6], ','))
                {
                    int index = stoi(position);
                    if (index < 1 || index >= PATTERN_SIZE)
                        throw out_of_range("forbidden index must be 1..8");
                    rule.forbidden[index] = true;
                }
            }
            if (fields.size() == 8 && !fields[7].empty() && fields[7] != "-") {
                for (const auto& position : splitText(fields[7], ',')) {
                    int index = stoi(position);
                    if (index < 1 || index >= PATTERN_SIZE)
                        throw out_of_range("required index must be 1..8");
                    if (rule.forbidden[index])
                        throw invalid_argument("position cannot be both required and neverexist");
                    rule.required[index] = true;
                }
            }
            loaded.push_back(std::move(rule));
        }
        catch (const exception& e)
        {
            cerr << "Invalid rule at line " << lineNumber << ": " << e.what() << '\n';
            return false;
        }
    }
    rules = std::move(loaded);
    return true;
}

bool saveRuleFile(const string& filename, const vector<TemplateRule>& rules)
{
    ofstream output(filename);
    if (!output) return false;
    output << "# name|pattern|weight|rotation|flipX|flipY|neverexistIndices|requiredIndices\n";
    for (const auto& rule : rules)
    {
        output << rule.name << '|' << rule.pattern.toString() << '|'
            << rule.weight << '|' << (rule.allowRotation ? 1 : 0) << '|'
            << (rule.allowFlipX ? 1 : 0) << '|'
            << (rule.allowFlipY ? 1 : 0) << '|';
        bool first = true;
        for (int i = 1; i < PATTERN_SIZE; ++i)
        {
            if (!rule.forbidden[i]) continue;
            if (!first) output << ',';
            output << i;
            first = false;
        }
        if (first) output << '-';
        output << '|';
        first = true;
        for (int i = 1; i < PATTERN_SIZE; ++i) {
            if (!rule.required[i]) continue;
            if (!first) output << ',';
            output << i;
            first = false;
        }
        if (first) output << '-';
        output << '\n';
    }
    return static_cast<bool>(output);
}

void runRuleQuery(const string& ruleFile, const string& patternText, bool trace)
{
    vector<TemplateRule> rules;
    if (!loadRuleFile(ruleFile, rules))
        throw runtime_error("Cannot load rule file: " + ruleFile);
    if (!validPatternCharacters(patternText))
        throw invalid_argument("Query must be a nine-character pattern using 0,1,2..9,A..L");
    TemplateIndexes indexes = buildTemplateIndexes(rules);
    SmartPattern actual(patternText);
    MatchResult match = findTemplateCandidates(rules, indexes, actual);
    cout << "\n=== RULE QUERY ===\n";
    cout << "Rules loaded: " << rules.size() << '\n';
    cout << "Actual: " << actual.toString() << '\n';
    cout << "Selected stage: " << match.stage << '\n';
    cout << "Candidates: " << match.candidates.size() << '\n';
    for (const auto& candidate : match.candidates)
    {
        cout << "---\n";
        printCandidate(candidate, rules);
    }
    if (trace) traceTemplateLookup(rules, indexes, actual);
    printDictionaryStatistics(indexes);
}

void runExhaustiveTests()
{
    cout << "\n=== EXHAUSTIVE CHARACTER TESTS ===\n";
    bool x = true, y = true, rotation = true, half = true, negative = true, valid = true;
    for (char c : CHARACTER_SET)
    {
        x &= flipCharacter(flipCharacter(c, true, false), true, false) == c;
        y &= flipCharacter(flipCharacter(c, false, true), false, true) == c;
        rotation &= rotateCharacter(c, 4) == c;
        half &= rotateCharacter(rotateCharacter(c, 2), 2) == c;
        negative &= rotateCharacter(c, -1) == rotateCharacter(c, 3);
        valid &= CHARACTER_SET.find(rotateCharacter(c, 1)) != string::npos;
        valid &= CHARACTER_SET.find(flipCharacter(c, true, false)) != string::npos;
        valid &= CHARACTER_SET.find(flipCharacter(c, false, true)) != string::npos;
    }
    check(x, "All 20 characters restore after two X flips");
    check(y, "All 20 characters restore after two Y flips");
    check(rotation, "All 20 characters restore after 360-degree rotation");
    check(half, "All 20 characters restore after two 180-degree rotations");
    check(negative, "Negative rotations match positive equivalents");
    check(valid, "All character transformations remain in the character set");
    cout << "\n=== POSITION MAPPING TESTS ===\n";
    bool permutations = true, center = true;
    for (int fx = 0; fx < 2; ++fx)
        for (int fy = 0; fy < 2; ++fy)
            for (int turns = 0; turns < 4; ++turns)
            {
                auto mapping = makePositionMapping(fx != 0, fy != 0, turns);
                permutations &= set<int>(mapping.begin(), mapping.end()).size() == 9;
                center &= mapping[0] == 0;
            }
    check(permutations, "All 16 position transformations are permutations");
    check(center, "All position transformations preserve the center");
    cout << "\n=== FORBIDDEN MASK TESTS ===\n";
    bool restoreRotation = true, restoreFlip = true, counts = true, align = true;
    for (int bits = 0; bits < 256; ++bits)
    {
        ForbiddenMask mask{};
        for (int i = 1; i < PATTERN_SIZE; ++i)
            mask[i] = (bits & (1 << (i - 1))) != 0;
        restoreRotation &= transformForbiddenMask(mask, false, false, 4) == mask;
        restoreFlip &= transformForbiddenMask(
            transformForbiddenMask(mask, true, false, 0), true, false, 0) == mask;
        auto originalCount = count(mask.begin(), mask.end(), true);
        for (int fx = 0; fx < 2; ++fx)
            for (int fy = 0; fy < 2; ++fy)
                for (int turns = 0; turns < 4; ++turns)
                {
                    auto transformed = transformForbiddenMask(mask, fx != 0, fy != 0, turns);
                    counts &= count(transformed.begin(), transformed.end(), true) == originalCount;
                    auto mapping = makePositionMapping(fx != 0, fy != 0, turns);
                    for (int i = 0; i < PATTERN_SIZE; ++i)
                        align &= transformed[i] == mask[mapping[i]];
                }
    }
    check(restoreRotation, "All 256 forbidden masks restore after 360 degrees");
    check(restoreFlip, "All 256 forbidden masks restore after two X flips");
    check(counts, "Forbidden transformations preserve marked-cell counts");
    check(align, "Forbidden masks follow the same position mappings as patterns");
    cout << "\n=== DICTIONARY CONSISTENCY TESTS ===\n";
    TemplateRule rule = makeRule("Consistency", "160100000");
    disableTransformations(rule);
    auto indexes = buildTemplateIndexes(vector<TemplateRule>{rule});
    bool stages = true;
    for (int offset : DICTIONARY_LOOKUP_ORDER)
        stages &= indexes.dictionaries.find(offset) != indexes.dictionaries.end();
    check(stages, "All seven dictionary slots are initialized");
    check(indexes.dictionaries.at(DICTIONARY_PRIMARY).count("160100000") == 1,
        "Exact dictionary stores original pattern");
    check(indexes.dictionaries.at(DICTIONARY_CONNECTED).count("160100000") == 1,
        "Connected dictionary stores connected key");
    check(indexes.dictionaries.at(DICTIONARY_OCCUPANCY).count("110100000") == 1,
        "Occupancy dictionary stores normalized key");
    check(indexes.dictionaries.at(DICTIONARY_CONNECTED_OCCUPANCY).count("110100000") == 1,
        "Combined dictionary stores connected occupancy key");
}

void runExtendedTests()
{
    cout << "\n=== EXTENDED FUNCTIONAL TESTS ===\n";
    check(validPatternCharacters("160100000"), "Pattern validator accepts valid pattern");
    check(!validPatternCharacters("16?100000"), "Pattern validator rejects unknown characters");
    check(!validPatternCharacters("123"), "Pattern validator rejects incorrect length");
    check(!evaluateFixture({ "x", "unverified", "160100000", "160100000" }).has_value(),
        "Unknown fixture function is not fabricated");
    auto actual = evaluateFixture({ "x", "connected", "160100000", "160100000" });
    check(actual.has_value() && actual->toString() == "160100000",
        "Differential fixture evaluator handles connected simplification");
    auto occupied = evaluateFixture({ "x", "occupancy", "160100000", "110100000" });
    check(occupied.has_value() && occupied->toString() == "110100000",
        "Differential fixture evaluator handles occupancy simplification");
    vector<TemplateRule> source{ makeRule("Round Trip", "160100000", 3) };
    source[0].forbidden[4] = true;
    source[0].required[3] = true;
    const string tempFile = "GDSmartTemplate_roundtrip_test.tmp";
    bool saved = saveRuleFile(tempFile, source);
    vector<TemplateRule> restored;
    bool loaded = saved && loadRuleFile(tempFile, restored);
    check(loaded && restored.size() == 1 &&
        restored[0].name == source[0].name &&
        restored[0].pattern == source[0].pattern &&
        restored[0].weight == source[0].weight &&
        restored[0].forbidden == source[0].forbidden &&
        restored[0].required == source[0].required,
        "Rule database save/load round trip");
    std::error_code error;
    filesystem::remove(tempFile, error);
}

void runNeverExistTests() {
    cout << "\n=== NEVEREXIST / TEMPLATE ONLY TESTS ===\n";
    check(setTemplateOnlyCheckbox(true, true) == TemplateOnlyState::Required,
        "Template Only defaults to required occupied");
    check(setTemplateOnlyCheckbox(true, false) == TemplateOnlyState::NeverExist,
        "Unchecked checkbox selects neverexist");
    check(setTemplateOnlyCheckbox(false, false) == TemplateOnlyState::Wildcard,
        "Non-Template Only block is a wildcard");
    TemplateOnlyStates states{};
    states[1] = TemplateOnlyState::NeverExist;
    states[4] = TemplateOnlyState::Required;
    auto masks = makeTemplateOnlyMasks(states);
    check(masks.neverexist[1] && masks.required[4] && !masks.required[1],
        "Checkbox states create non-overlapping masks");
    check(string(templateOnlyTexture(states[1], 1)) == "NeverExist.png" &&
          string(templateOnlyTexture(states[1], 2)) == "NeverExist-hd.png" &&
          string(templateOnlyTexture(states[1], 4)) == "NeverExist-uhd.png",
        "NeverExist textures selected by scale");
    TemplateRule rule = makeRule("Constraints", "100000000");
    disableTransformations(rule);
    rule.forbidden = masks.neverexist;
    rule.required = masks.required;
    vector<TemplateRule> rules{rule};
    TemplateCandidate candidate;
    check(validateCandidate(rules, candidate, SmartPattern("100020000")),
        "Required occupied and neverexist empty accepted");
    check(!validateCandidate(rules, candidate, SmartPattern("120020000")),
        "Neverexist rejects occupied position");
    check(!validateCandidate(rules, candidate, SmartPattern("100000000")),
        "Required position rejects empty cell");
    candidate.quarterTurns = 1;
    auto rotatedForbidden = transformForbiddenMask(rule.forbidden, false, false, 1);
    auto rotatedRequired = transformForbiddenMask(rule.required, false, false, 1);
    check(rotatedForbidden[3] && rotatedRequired[1],
        "Required and neverexist rotate together");
    rule.forbidden[4] = true;
    rules[0] = rule;
    candidate.quarterTurns = 0;
    check(!validateCandidate(rules, candidate, SmartPattern("100020000")),
        "Conflicting required and neverexist masks rejected");
    const string oldFile = "GDSmartTemplate_legacy_test.tmp";
    { ofstream out(oldFile); out << "Legacy|100000000|1|0|0|0|1\n"; }
    vector<TemplateRule> legacy;
    check(loadRuleFile(oldFile, legacy) && legacy.size() == 1 &&
          legacy[0].forbidden[1] && !legacy[0].required[1],
        "Legacy seven-field rule files remain supported");
    error_code error; filesystem::remove(oldFile, error);
}

void printCommandHelp(const char* executable)
{
    cout << "\nUsage:\n"
        << "  " << executable << "                    Run tests and demonstrations\n"
        << "  " << executable << " --test             Run regression and extended tests\n"
        << "  " << executable << " --fixtures FILE    Compare observed game outputs\n"
        << "  " << executable << " --query RULES PATTERN [--trace]\n"
        << "  " << executable << " --example-rules FILE\n"
        << "  " << executable << " --audit            Show verified dictionary evidence\n"
        << "  " << executable << " --help\n";
}

void runControllerTests()
{
    cout << "\n=== GHIDRA CONTROLLER TESTS ===\n";
    vector<TemplateRule> rules{ makeRule("Controller fixture", "160100000", 3) };
    disableTransformations(rules[0]);
    TemplateIndexes indexes = buildTemplateIndexes(rules);
    SmartTemplateController controller;
    ControllerOptions options;
    options.allowRotation = false;
    auto first = controller.lookup(rules, indexes, SmartPattern("160100000"), options);
    check(first.found && !first.fromCache && first.quarterTurns == 0,
        "Controller finds a matching pattern");
    auto cached = controller.lookup(rules, indexes, SmartPattern("160100000"), options);
    check(cached.found && cached.fromCache && controller.cacheSize() == 1,
        "Controller reuses cached results");
    controller.clearCache();
    check(controller.cacheSize() == 0, "Controller cache can be cleared");

    vector<TemplateRule> rotationRules{ makeRule("Rotated", "160100000", 1) };
    disableTransformations(rotationRules[0]);
    TemplateIndexes rotationIndexes = buildTemplateIndexes(rotationRules);
    SmartPattern rotated = rotatePattern(rotationRules[0].pattern, 1);
    auto rotatedResult = controller.lookup(rotationRules, rotationIndexes, rotated);
    check(rotatedResult.found && rotatedResult.quarterTurns != 0,
        "Controller searches additional 90-degree orientations");

    auto unknown = makeSecondPassPattern("160100000", nullopt);
    check(!unknown.has_value(), "Unknown game suffix constant is not invented");
    auto known = makeSecondPassPattern("12345ABCD", string("ABCD"));
    check(known.has_value() && known->empty(),
        "Suffix transformation clears identical result");
    auto changed = makeSecondPassPattern("12345WXYZ", string("ABCD"));
    check(changed.has_value() && *changed == "12345ABCD",
        "Suffix transformation uses five-byte prefix and four-byte constant");
}

void runGameLookupTests()
{
    cout << "\n=== GHIDRA LOOKUP TESTS ===\n";
    vector<TemplateRule> rules{ makeRule("Lookup fixture", "160100000", 2) };
    disableTransformations(rules[0]);
    TemplateIndexes indexes = buildTemplateIndexes(rules);
    const SmartPattern exact("160100000");
    const SmartPattern occupancy("170100000");
    auto direct = findGameTemplateCandidates(rules, indexes, exact);
    check(!direct.match.candidates.empty() && !direct.usedFallback &&
        direct.match.dictionaryOffset == 0x38,
        "Game lookup prioritizes direct exact match");
    GameLookupOptions disabled;
    disabled.suppressFallback = true;
    auto blocked = findGameTemplateCandidates(rules, indexes, occupancy, disabled);
    check(blocked.match.candidates.empty(),
        "param_3 suppresses fallback after exact miss");
    auto fallback = findGameTemplateCandidates(rules, indexes, occupancy);
    check(!fallback.match.candidates.empty() && fallback.usedFallback &&
        fallback.match.dictionaryOffset == 0x50,
        "Game lookup finds occupancy fallback in normal mode");
    check(fallback.transformIndex == 1,
        "Game lookup records occupancy transformation index");
    auto missing = findGameTemplateCandidates(rules, indexes, SmartPattern("999999999"));
    check(missing.match.candidates.empty(), "Game lookup returns no match when absent");
    check(!gameTransformKey(exact, 3, nullopt).has_value(),
        "Game lookup does not invent unknown suffix bytes");
    check(gameTransformKey(SmartPattern("12345WXYZ"), 4, string("ABCD")).has_value(),
        "Extended suffix transform accepts supplied constant");
    // 0x48 is only searched in extended mode. Use a direct key fixture.
    TemplateIndexes extendedIndexes;
    for (int offset : DICTIONARY_LOOKUP_ORDER)
        extendedIndexes.dictionaries[offset] = {};
    TemplateCandidate candidate;
    candidate.ruleIndex = 0;
    candidate.weight = 2;
    insertCandidate(extendedIndexes, 0x48, occupancy.toString(), candidate);
    auto normal = findGameTemplateCandidates(rules, extendedIndexes, occupancy);
    check(normal.match.candidates.empty(), "Normal lookup excludes dictionary 0x48");
    GameLookupOptions extended;
    extended.extendedFallback = true;
    auto extra = findGameTemplateCandidates(rules, extendedIndexes, occupancy, extended);
    check(!extra.match.candidates.empty() && extra.match.dictionaryOffset == 0x48,
        "Extended lookup includes dictionary 0x48");
}

void runGameDictionaryReferenceTests()
{
    cout << "\n=== GHIDRA DICTIONARY REFERENCE TESTS ===\n";
    vector<TemplateRule> rules{ makeRule("Reference fixture", "160100000", 2) };
    disableTransformations(rules[0]);
    auto prototype = buildTemplateIndexes(rules);
    auto references = makeGameReferenceFixture(prototype);
    auto primary = resolveGameReferences(rules, references, 0x38,
        "160100000", SmartPattern("160100000"));
    check(primary.size() == 1,
        "Primary dictionary resolves candidate objects directly");
    auto fallback = resolveGameReferences(rules, references, 0x50,
        "110100000", SmartPattern("170100000"));
    check(fallback.size() == 1,
        "Fallback string reference resolves through primary dictionary");
    references.primary.clear();
    auto dangling = resolveGameReferences(rules, references, 0x50,
        "110100000", SmartPattern("170100000"));
    check(dangling.empty(),
        "Dangling fallback string reference cannot invent candidates");
    auto absent = resolveGameReferences(rules, references, 0x48,
        "110100000", SmartPattern("170100000"));
    check(absent.empty(),
        "Unpopulated extended dictionary stays empty");
}

void runReferenceBackedLookupTests()
{
    cout << "\n=== REFERENCE-BACKED LOOKUP TESTS ===\n";
    vector<TemplateRule> rules{ makeRule("Reference lookup", "160100000", 2) };
    disableTransformations(rules[0]);
    auto indexes = makeGameReferenceFixture(buildTemplateIndexes(rules));
    auto exact = findReferenceBackedGameCandidates(rules, indexes, SmartPattern("160100000"));
    check(exact.match.candidates.size() == 1 && exact.match.dictionaryOffset == 0x38,
        "Reference-backed exact lookup uses primary dictionary");
    auto fallback = findReferenceBackedGameCandidates(rules, indexes, SmartPattern("170100000"));
    check(fallback.match.candidates.size() == 1 && fallback.match.dictionaryOffset == 0x50,
        "Reference-backed occupancy lookup resolves primary keys");
    check(fallback.transformIndex == 1 && fallback.usedFallback,
        "Reference-backed lookup preserves transform index and fallback flag");
    auto suppressed = findReferenceBackedGameCandidates(rules, indexes,
        SmartPattern("170100000"), GameLookupOptions{ true, false, nullopt });
    check(suppressed.match.candidates.empty(),
        "Reference-backed lookup honors fallback suppression");
    indexes.primary.clear();
    auto dangling = findReferenceBackedGameCandidates(rules, indexes, SmartPattern("170100000"));
    check(dangling.match.candidates.empty(),
        "Reference-backed lookup ignores dangling references");
    auto absent = findReferenceBackedGameCandidates(rules, indexes,
        SmartPattern("000000000"), GameLookupOptions{ false, true, nullopt });
    check(absent.match.candidates.empty(),
        "Reference-backed extended lookup does not fabricate missing dictionaries");
    check(GAME_DICTIONARY_EVIDENCE.size() == DICTIONARY_LOOKUP_ORDER.size() &&
        equal(GAME_DICTIONARY_EVIDENCE.begin(), GAME_DICTIONARY_EVIDENCE.end(),
            DICTIONARY_LOOKUP_ORDER.begin(),
            [](const DictionaryEvidence& e, int offset) { return e.offset == offset; }),
        "Dictionary evidence follows exported lookup order");
}

void printExportDictionaryAudit()
{
    cout << "\n=== EXPORTED FUNCTION EVIDENCE AUDIT ===\n";
    cout << "FUN_1403b9000: dictionary order and string-reference lookup observed\n";
    cout << "FUN_1403b7540: connected simplification export available\n";
    cout << "FUN_1403b7ce0: occupancy simplification export available\n";
    cout << "FUN_1403b7df0: suffix transformation export available\n";
    cout << "FUN_1403b8e90: weighted selection export available\n";
    cout << "Dictionary construction for 0x48/0x58/0x68: not identified in exports\n";
    cout << "Fallback string-reference fixture: implemented; game builder unverified\n";
    cout << "FUN_1401b5860: primary insertion then FUN_1403b6f70 call observed\n";
}

// ============================================================
// MAIN
// ============================================================

int main(int argc, char** argv)
{
    try
    {
        if (argc > 1)
        {
            const string command = argv[1];
            if (command == "--help") { printCommandHelp(argv[0]); return 0; }
            if (command == "--audit" && argc == 2) { printDictionaryEvidence(); return 0; }
            if (command == "--fixtures" && argc == 3)
                return runFixtureFile(argv[2]);
            if (command == "--query" && (argc == 4 || argc == 5))
            {
                runRuleQuery(argv[2], argv[3], argc == 5 && string(argv[4]) == "--trace");
                return 0;
            }
            if (command == "--example-rules" && argc == 3)
            {
                vector<TemplateRule> rules{ makeRule("Example Block", "160100000", 10) };
                rules[0].forbidden[5] = true;
                rules[0].required[3] = true;
                if (!saveRuleFile(argv[2], rules))
                    throw runtime_error("Could not write example rule file");
                cout << "Example rules saved to " << argv[2] << '\n';
                return 0;
            }
            if (command != "--test" || argc != 2)
            {
                printCommandHelp(argv[0]);
                return 2;
            }
        }

        cout << "Geometry Dash Smart Template Reconstruction\n";
        cout << "===========================================\n\n";
        runAutomatedTests();
        runExhaustiveTests();
        runExtendedTests();
        runNeverExistTests();
        runControllerTests();
        runGameLookupTests();
        runGameDictionaryReferenceTests();
        runReferenceBackedLookupTests();
        cout << "\n=== FINAL TEST TOTALS ===\n";
        cout << "Tests passed: " << testsPassed << '\n';
        cout << "Tests failed: " << testsFailed << '\n';
        if (argc > 1) return testsFailed == 0 ? 0 : 1;

        demonstrateTransformations();
        demonstrateCharacterRotations();
        demonstrateConnectedSimplification();
        demonstrateFallbackPriority();
        demonstrateTemplateMatching();
        demonstrateForbiddenCells();
        demonstrateLookupTrace();
        printReconstructionStatus();
        printExportDictionaryAudit();
        printDictionaryEvidence();
        cout << "\nProgram completed.\n";
        return testsFailed == 0 ? 0 : 1;
    }
    catch (const exception& e)
    {
        cerr << "\nFATAL ERROR: " << e.what() << '\n';
        return 1;
    }
}
