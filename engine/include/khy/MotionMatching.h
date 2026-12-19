#pragma once
// Motion matching (task 46d, docs/MOTION_MATCHING.md): instead of a graph of states and blends that says which clip plays
// when, every frame of a set of clips goes into a database with a few numbers that describe it: where the feet are and
// how fast they move, how fast the hips move, and where the character will be (and face) a third, two thirds and one
// second later. While the game runs, a query made of the pose playing now and the path the player asks for is compared
// with every frame, and the closest one is where the animation jumps to. The switch is covered by inertialization
// (khy/Inertialization.h), so it does not pop. More clips give more choices; nothing has to be wired by hand.
//
// Learned from (ideas only, no code copied):
//   - Simon Clavet, "Motion Matching and The Road to Next-Gen Animation", GDC 2016 (Ubisoft, For Honor): the idea, the
//     pose + future trajectory features, searching every few frames and not jumping to where it already is;
//   - Daniel Holden, Oussama Kanoun, Maksym Perepichka, Tiberiu Popa, "Learned Motion Matching", ACM Transactions on
//     Graphics 39(4), SIGGRAPH 2020, and Holden's companion article "Code vs Data Driven Displacement" and the
//     motion matching write-up on theorangeduck.com (2020-2021): this feature layout (foot positions and velocities, hip
//     velocity, three future positions and facings, each group normalised by its spread and weighted), and predicting
//     the asked-for path with a critically damped spring;
//   - David Bollo, "Inertialization", GDC 2018, through khy/Inertialization.h, for the switch.
// The learned part of Holden et al. (networks that replace the database) is not used: the database is small enough to
// search directly (a few thousand frames, well under a tenth of a millisecond).
//
// Pure CPU and deterministic, like khy::AnimPlayer: no clocks, no randomness, so it runs in replays and on a server.
#include "khy/Animator.h"
#include "khy/Inertialization.h"

#include <glm/glm.hpp>

#include <array>
#include <string>
#include <vector>

namespace khy {

struct ModelData;

namespace mm {

// The feature groups, in the order they sit in a feature vector.
enum class Group : uint8_t { FootPos, FootVel, HipVel, TrajPos, TrajDir, Count };
// How many numbers each feature vector has: 2 feet x 3 + 2 feet x 3 + 3 + 3 future points x 2 (ground plane) + 3 x 2.
inline constexpr int kFeatures = 27;
// The seconds ahead the three trajectory points look.
inline constexpr std::array<float, 3> kTrajTimes{ 1.0f / 3.0f, 2.0f / 3.0f, 1.0f };
// Readable names of the groups ("foot positions").
const char* groupName(Group g);
// The first number of a group in a feature vector, and how many it has.
int groupStart(Group g);
int groupSize(Group g); // (see groupStart)

// What goes into a database and how much each part counts.
struct DatabaseOptions {
    std::vector<int> clips;          // the clips to use (AnimationSet indexes); empty = all of them
    std::vector<bool> loops;         // per entry of `clips`: plays looping (a missing entry: looping when its name has "Loop")
    float sampleRate = 30.0f;        // frames per second taken from each clip
    std::array<float, int(Group::Count)> weights{ 0.75f, 1.0f, 1.0f, 2.0f, 1.5f }; // per group, after normalising (path 2: task 46d-b)
};

// One frame of the database: which clip, which time.
struct Entry {
    int clip = -1;
    float time = 0.0f; // seconds into the clip
    bool loop = true;
};

// The result of a search.
struct Match {
    int frame = -1;       // database frame, -1 = none
    float cost = 0.0f;    // squared distance in normalised, weighted feature space
    std::array<float, int(Group::Count)> groupCost{}; // the cost split per group (for the editor)
};

// The database: every frame's feature vector, normalised. Built once per model and clip list.
class Database {
public:
    // Reads the clips. Needs the model's bones: the feet ("foot_l"/"foot_r" or any name canonicalBoneName maps there,
    // Mixamo's LeftFoot...), the hips ("pelvis"). False with `error` when they are missing or no clip has frames.
    // The trajectory comes from root motion (AnimationSet::extractRootMotion), else the hips' drift, else (a clip played
    // in place) the pace its planted foot slides back at.
    [[nodiscard]] bool build(const AnimationSet& set, const ModelData& model, const DatabaseOptions& options, std::string& error);

    // Frames in the database.
    int frameCount() const { return int(m_entries.size()); }
    // Which clip and time a frame is.
    const Entry& entry(int frame) const { return m_entries[size_t(frame)]; }
    // A frame's feature vector, normalised and weighted (kFeatures numbers).
    const float* features(int frame) const { return &m_features[size_t(frame) * kFeatures]; }
    // A frame's feature vector as measured: metres, metres per second, unit directions (the editor draws these).
    const float* rawFeatures(int frame) const { return &m_raw[size_t(frame) * kFeatures]; }
    // The clips it was built from.
    const std::vector<int>& clips() const { return m_clips; } // (AnimationSet indexes)
    // The frame of `clip` nearest `time`, or -1 when the clip is not in the database.
    int frameOf(int clip, float time) const;
    // A measured feature vector -> the normalised, weighted form `search` compares.
    void normalise(const float* raw, float* out) const;
    // The nearest frame to `query` (normalised). Frames of `skipClip` within `skipWindow` seconds of `skipTime` are passed
    // over: no jumping to where the animation already is (Clavet). `best` (optional, up to its size) gets the closest few.
    Match search(const float* query, int skipClip = -1, float skipTime = 0.0f, float skipWindow = 0.2f, // (see above)
                 std::vector<Match>* best = nullptr) const;
    // Squared distance of `query` to one frame, per group.
    Match cost(const float* query, int frame) const;
    // The bones it measures (model bone indexes).
    int leftFoot() const { return m_feet[0]; }
    int rightFoot() const { return m_feet[1]; } // (as leftFoot)
    int hips() const { return m_hips; }         // the pelvis bone
    // A clip played in place: the velocity its feet say it walks at (model space, m/s); zero for one that travels by
    // itself (root motion, hips) or stands.
    glm::vec3 pace(int clip) const { return clip >= 0 && size_t(clip) < m_pace.size() ? m_pace[size_t(clip)] : glm::vec3(0.0f); }
    // True once build() has succeeded.
    [[nodiscard]] bool ready() const { return !m_entries.empty(); }
    // The fastest any frame travels over the path ahead (m/s): the matcher's own velocity never runs past it (task 46d-b).
    float topSpeed() const { return m_topSpeed; }
    // How low the clips ever put each foot's ankle and ball (model space y, m): the floor they stand on (task 46d-d).
    float ankleFloor() const { return m_floor[0]; }
    float ballFloor() const { return m_floor[1]; } // (the balls', as ankleFloor)
    // The balls of the feet (model bone indexes; -1 when the rig has none).
    int leftBall() const { return m_balls[0]; }
    int rightBall() const { return m_balls[1]; } // (as leftBall)

private:
    std::vector<Entry> m_entries;
    std::vector<float> m_raw, m_features;
    std::array<float, kFeatures> m_mean{}, m_scale{};
    std::vector<int> m_clips;
    std::array<int, 2> m_feet{ -1, -1 }, m_balls{ -1, -1 };
    std::array<float, 2> m_floor{ 0.0f, 0.0f }; // ankle, ball
    int m_hips = -1;
    float m_sampleRate = 30.0f;
    float m_topSpeed = 0.0f;
    std::vector<std::array<int, 2>> m_span;
    std::vector<glm::vec3> m_pace; // per clip: first frame and how many (-1: not in the database)
};

// No foot through the floor (task 46d-d, the body rule "no clipping"): a jump between frames blends the old pose into
// the new one for a moment, and that blend can bend a leg so its toes go under the ground (15 cm on the UAL mannequin
// from a jog into a sprint). This lifts the whole body (the hips) just enough that neither foot's ankle nor ball is lower
// than the clips ever put it (Database::ankleFloor, ballFloor). Call it on the matcher's pose, with the model the
// database was built from. Returns the lift (m, model space up; 0 when the feet were above the floor).
float keepFeetAboveFloor(const ModelData& model, const Database& db, Pose& pose);

// The path the player asks for, in the character's own space (x right, z forward along its facing, metres):
// where it will be and which way it will face at kTrajTimes. Made by predict().
struct Trajectory {
    std::array<glm::vec2, 3> pos{};
    std::array<glm::vec2, 3> dir{ glm::vec2(0, 1), glm::vec2(0, 1), glm::vec2(0, 1) };
};

// Predicts the path with a spring (Holden, "Spring-It-On"): the velocity goes from `velocity` toward `desiredVelocity`
// with half of the gap closed every `halfLife` seconds, and the facing likewise from straight ahead toward `desiredFacing`.
// All in the character's own space (z = forward); facings are unit vectors.
Trajectory predict(glm::vec2 velocity, glm::vec2 desiredVelocity, glm::vec2 desiredFacing, float halfLife = 0.25f);

// Plays a database: give it the path the player wants each frame, it picks frames and makes the pose.
class Matcher {
public:
    // Seconds between searches (Clavet: every few frames is enough).
    float searchEvery = 0.1f;
    // A jump has to be this much cheaper than staying (normalised cost), or it stays: fewer needless jumps.
    float jumpMargin = 0.05f;
    // How quickly the predicted path follows the stick (seconds to halve the gap).
    float halfLife = 0.25f;
    // Half-life of the inertialization that covers each jump.
    float blendHalfLife = 0.1f;

    // Uses `db` (kept by pointer: it has to outlive the matcher) and starts on its first frame.
    void start(const AnimationSet& set, const Database& db);
    // What the player asks for, in the character's own space (z forward): a velocity in metres per second and the way to
    // face (a unit vector; zero keeps the facing).
    void setGoal(glm::vec2 velocity, glm::vec2 facing);
    // Moves on by dt: searches when it is time, advances the clip time, samples and inertializes into `out`.
    void update(float dt, Pose& out);
    // The ground travel the playing clip made during the last update, in model space (root motion: the character moves by
    // it, turned by the instance like AnimPlayer::rootMotion). A clip played in place moves at its pace().
    glm::vec3 travel() const { return m_travel; }
    // Where it is now.
    int clip() const { return m_clip; }
    float time() const { return m_time; } // seconds into clip()
    // The last search: what it picked (frame -1 when it stayed) and what it compared.
    const Match& lastMatch() const { return m_lastMatch; }
    const std::vector<Match>& lastBest() const { return m_lastBest; }          // the closest few it compared
    const Trajectory& goal() const { return m_goal; }                          // the path the player asked for
    const std::array<float, kFeatures>& lastQuery() const { return m_query; }  // the query it searched with (normalised)
    // Searches and jumps since start.
    uint64_t searches() const { return m_searches; }
    uint64_t jumps() const { return m_jumps; } // searches that moved it to another frame
    // The database and the clips it plays (null before start).
    const Database* database() const { return m_db; }
    const AnimationSet* clips() const { return m_set; } // (see database)

private:
    // The query from the frame playing now plus the goal and velocity; jumps to the nearest frame when it beats this one.
    void search();
    const AnimationSet* m_set = nullptr;
    const Database* m_db = nullptr;
    int m_clip = -1;
    float m_time = 0.0f;
    bool m_loop = true;
    float m_sinceSearch = 1e9f;
    glm::vec2 m_velocity{ 0.0f }, m_wantVelocity{ 0.0f }, m_wantFacing{ 0.0f, 1.0f };
    Trajectory m_goal;
    std::array<float, kFeatures> m_query{};
    Match m_lastMatch;
    std::vector<Match> m_lastBest;
    glm::vec3 m_travel{ 0.0f };
    PoseInertializer m_inertia;
    uint64_t m_searches = 0, m_jumps = 0;
};

} // namespace mm
} // namespace khy
