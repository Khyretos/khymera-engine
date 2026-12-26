#include "khy/OrderMenus.h"

#include "khy/JsonRead.h"
#include "khy/Orders.h"

#include <nlohmann/json.hpp>

namespace khy {

namespace {

bool menuNote(const std::string& key) { return key.rfind("//", 0) == 0; }

// The fields of `j` over `out`; false (with why) when one has the wrong type.
bool readOrderFields(const nlohmann::json& j, OrderInfo& out, const std::string& where, std::string* why) {
    for (const auto& [k, v] : j.items()) {
        if (menuNote(k) || k == "order" || k == "like" || k == "id") continue;
        std::string* text = k == "word" ? &out.word : k == "status" ? &out.status : k == "icon" ? &out.icon : k == "picture" ? &out.picture : nullptr;
        if (text) {
            if (!v.is_string()) {
                if (why) *why = where + ": \"" + k + "\" must be text";
                return false;
            }
            *text = v.get<std::string>();
        } else if (k == "soon") {
            if (!v.is_boolean()) {
                if (why) *why = where + ": \"soon\" must be true or false";
                return false;
            }
            out.soon = v.get<bool>();
        }
        // (other fields are the game's own: kept in the file, not read here)
    }
    return true;
}

} // namespace

void OrderMenus::clear() {
    m_orders.clear();
    m_menus.clear();
}

bool OrderMenus::load(const nlohmann::json& doc, std::string* why) try {
    auto fail = [&](const std::string& reason) {
        if (why) *why = reason;
        return false;
    };
    if (!doc.is_object()) return fail("orders.json must be a table");
    std::map<std::string, OrderInfo> orders;
    if (const auto it = doc.find("orders"); it != doc.end()) {
        if (!it->is_object()) return fail("\"orders\" must be a table of orders by name");
        for (const auto& [name, j] : it->items()) {
            if (menuNote(name)) continue;
            if (!validOrderName(name)) return fail("\"" + name + "\" is not an order name (letters, digits, _ - ., a letter first)");
            if (!j.is_object()) return fail("orders." + name + " must be a table");
            OrderInfo o;
            o.order = name;
            if (!readOrderFields(j, o, "orders." + name, why)) return false;
            orders[name] = std::move(o);
        }
    }
    std::map<std::string, std::vector<OrderInfo>> menus;
    if (const auto it = doc.find("menus"); it != doc.end()) {
        if (!it->is_object()) return fail("\"menus\" must be a table of lists by name");
        for (const auto& [name, list] : it->items()) {
            if (menuNote(name)) continue;
            if (!list.is_array()) return fail("menus." + name + " must be a list");
            std::vector<OrderInfo>& entries = menus[name];
            for (size_t i = 0; i < list.size(); ++i) {
                const nlohmann::json& e = list[i];
                const std::string where = "menus." + name + "[" + std::to_string(i + 1) + "]";
                std::string order;
                if (e.is_string()) order = e.get<std::string>();
                else if (e.is_object() && e.contains("order") && e["order"].is_string()) order = e["order"].get<std::string>();
                else return fail(where + " must be an order's name or a table with \"order\"");
                if (!validOrderName(order)) return fail(where + ": \"" + order + "\" is not an order name");
                OrderInfo o;
                if (const auto found = orders.find(order); found != orders.end()) o = found->second;
                o.order = order;
                if (e.is_object() && !readOrderFields(e, o, where, why)) return false;
                entries.push_back(std::move(o));
            }
        }
    }
    m_orders = std::move(orders);
    m_menus = std::move(menus);
    return true;
} catch (const std::exception& e) {
    return jsonread::refused(why, e);
}

const OrderInfo* OrderMenus::info(const std::string& order) const {
    const auto it = m_orders.find(order);
    return it != m_orders.end() ? &it->second : nullptr;
}

const std::vector<OrderInfo>* OrderMenus::menu(const std::string& name) const {
    const auto it = m_menus.find(name);
    return it != m_menus.end() ? &it->second : nullptr;
}

std::string OrderMenus::status(const std::string& order, const std::string& menuName) const {
    if (const std::vector<OrderInfo>* m = menuName.empty() ? nullptr : menu(menuName))
        for (const OrderInfo& e : *m)
            if (e.order == order && !e.status.empty()) return e.status;
    const OrderInfo* o = info(order);
    return o ? o->status : std::string();
}

std::vector<std::string> OrderMenus::orderNames() const {
    std::vector<std::string> out;
    out.reserve(m_orders.size());
    for (const auto& [name, o] : m_orders) out.push_back(name);
    return out;
}

std::vector<std::string> OrderMenus::menuNames() const {
    std::vector<std::string> out;
    out.reserve(m_menus.size());
    for (const auto& [name, m] : m_menus) out.push_back(name);
    return out;
}

} // namespace khy
