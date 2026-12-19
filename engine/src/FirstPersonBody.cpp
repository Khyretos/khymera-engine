#include "khy/FirstPersonBody.h"

#include "khy/ModelAsset.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <utility>

namespace khy {

namespace {

// "head", or a name ending in "head" after a separator (":", "_", "-", ".", " ").
bool isHeadName(const std::string& name) {
    std::string n;
    n.reserve(name.size());
    for (char c : name) n.push_back(char(std::tolower(static_cast<unsigned char>(c))));
    if (n == "head") return true;
    if (n.size() > 4 && n.compare(n.size() - 4, 4, "head") == 0) {
        const char sep = n[n.size() - 5];
        return sep == ':' || sep == '_' || sep == '-' || sep == '.' || sep == ' ' || sep == '|';
    }
    return false;
}

} // namespace

bool FirstPersonBody::attach(const ModelData& model) {
    m_head = -1;
    m_under.clear();
    m_seen = false;
    m_hasHeight = false;
    for (size_t i = 0; i < model.bones.size(); ++i) {
        if (isHeadName(model.bones[i].name)) {
            m_head = int(i);
            break;
        }
    }
    m_neck = -1;
    m_neckUnder.clear();
    if (m_head < 0) return false;
    {
        // The neck: the head's parent, when its name says neck ("neck_01", "mixamorig:Neck", "DEF-neck").
        const int p = model.bones[size_t(m_head)].parent;
        if (p >= 0) {
            std::string n;
            for (char c : model.bones[size_t(p)].name) n.push_back(char(std::tolower(static_cast<unsigned char>(c))));
            if (n.find("neck") != std::string::npos) m_neck = p;
        }
    }
    // Parents come before children (ModelData), so one pass finds every bone under the head.
    std::vector<char> in(model.bones.size(), 0);
    in[size_t(m_head)] = 1;
    m_under.push_back(m_head);
    for (size_t i = size_t(m_head) + 1; i < model.bones.size(); ++i) {
        const int p = model.bones[i].parent;
        if (p >= 0 && in[size_t(p)]) {
            in[i] = 1;
            m_under.push_back(int(i));
        }
    }
    if (m_neck >= 0) {
        std::vector<char> inNeck(model.bones.size(), 0);
        inNeck[size_t(m_neck)] = 1;
        m_neckUnder.push_back(m_neck);
        for (size_t i = size_t(m_neck) + 1; i < model.bones.size(); ++i) {
            const int p = model.bones[i].parent;
            if (p >= 0 && inNeck[size_t(p)]) {
                inNeck[i] = 1;
                m_neckUnder.push_back(int(i));
            }
        }
    }
    return true;
}

void FirstPersonBody::modify(std::vector<glm::mat4>& bones, bool fold) {
    if (m_head < 0 || size_t(m_head) >= bones.size()) return;
    const glm::vec3 joint = glm::vec3(bones[size_t(m_head)][3]);
    m_headModel = joint;
    m_seen = true;
    if (!fold) return;
    // About the head joint: p' = joint + (p - joint) * s, for the bone's frame and position alike.
    const float s = std::max(settings.headScale, 0.0f);
    glm::mat4 squeeze(1.0f);
    squeeze[0][0] = squeeze[1][1] = squeeze[2][2] = s;
    squeeze[3] = glm::vec4(joint * (1.0f - s), 1.0f);
    if (settings.foldNeck && m_neck >= 0 && size_t(m_neck) < bones.size()) {
        // The neck too, about its own base (its joint): neck, head and what hangs on them go into the
        // top of the chest. The eye still comes from the head joint seen above.
        const glm::vec3 base = glm::vec3(bones[size_t(m_neck)][3]);
        glm::mat4 sq(1.0f);
        sq[0][0] = sq[1][1] = sq[2][2] = s;
        sq[3] = glm::vec4(base * (1.0f - s), 1.0f);
        for (int b : m_neckUnder)
            if (size_t(b) < bones.size()) bones[size_t(b)] = sq * bones[size_t(b)];
        return;
    }
    for (int b : m_under)
        if (size_t(b) < bones.size()) bones[size_t(b)] = squeeze * bones[size_t(b)];
}

glm::vec3 FirstPersonBody::eye(const glm::mat4& model, const glm::vec3& feet, float yawDegrees, float pitchDegrees, float dt) {
    const float yaw = glm::radians(yawDegrees);
    const glm::vec3 flat(std::sin(yaw), 0.0f, -std::cos(yaw)); // yaw 0 looks along -Z (CameraRig)
    glm::vec3 head = m_seen ? glm::vec3(model * glm::vec4(m_headModel, 1.0f)) : feet + glm::vec3(0.0f, 1.55f, 0.0f);
    // The gimbal: height smoothed against the step bob; across, the head as drawn (a lean shows).
    const float h = head.y - feet.y;
    if (!m_hasHeight || settings.bobSmoothing <= 0.0f) {
        m_height = h;
        m_hasHeight = true;
    } else {
        m_height += (h - m_height) * (1.0f - std::exp(-settings.bobSmoothing * std::max(dt, 0.0f)));
    }
    // The lean: none to -54 degrees, eased in to all of it straight down. Measured on the mannequin
    // (task 229b): at -60 the eyes may not go further ahead or the feet drop behind the view's lower
    // edge; at -80 they must, or the belly hides the legs.
    const float down = std::clamp(-pitchDegrees / 90.0f, 0.0f, 1.0f);
    const float t = std::clamp((down - 0.6f) / 0.4f, 0.0f, 1.0f);
    const float follow = std::clamp(settings.swayFollow, 0.0f, 1.0f);
    glm::vec3 e(feet.x + (head.x - feet.x) * follow, feet.y + m_height + settings.up, feet.z + (head.z - feet.z) * follow);
    // The head's lead ahead of the feet (a run's forward lean), the part the gimbal left out: followed, eased, so the
    // eyes stay in front of the chest while the sideways sway and a lean back stay out of the view.
    const float along = glm::dot(glm::vec3(head.x - feet.x, 0.0f, head.z - feet.z), flat);
    const float lead = std::max(0.0f, along) * (1.0f - follow) * std::clamp(settings.leadFollow, 0.0f, 1.0f);
    const float k = settings.bobSmoothing > 0.0f ? 1.0f - std::exp(-settings.bobSmoothing * std::max(dt, 0.0f)) : 1.0f;
    m_lead += (lead - m_lead) * k;
    e += flat * m_lead;
    e += flat * (settings.forward + settings.lookDownForward * t * t * (3.0f - 2.0f * t));
    return e;
}

std::vector<SettingRef> FirstPersonBody::settingRefs(Settings& s, const std::string& prefix) {
    std::vector<SettingRef> refs;
    const auto number = [&](const char* name, float* v) {
        SettingRef r;
        r.key = prefix + name;
        r.number = v;
        refs.push_back(std::move(r));
    };
    number("up", &s.up);
    number("forward", &s.forward);
    number("lookDownForward", &s.lookDownForward);
    number("bobSmoothing", &s.bobSmoothing);
    number("swayFollow", &s.swayFollow);
    number("leadFollow", &s.leadFollow);
    number("headScale", &s.headScale);
    SettingRef fold;
    fold.key = prefix + "foldNeck";
    fold.flag = &s.foldNeck;
    refs.push_back(std::move(fold));
    return refs;
}

} // namespace khy
