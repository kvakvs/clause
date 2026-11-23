#include "index.hpp"
#include <iterator>
#include <set>
#include <utility>

// The tree of ordered_set tables (plan 21 step LIB10A, docs/runtime.md#ets-tables): one node per key in term order,
// where keys that compare equal (1 and 1.0) are one key. A walk steps from any key, held or not, to the nearest
// one, so fixation changes nothing here.
namespace clause::runtime::detail::ets {
namespace {
class TreeIndex final : public Index {
  public:
    explicit TreeIndex(std::size_t keypos) : nodes_(Order{keypos}) {}

    const Objects *find(const Key &key) const override {
        const auto found = nodes_.find(key);
        return found == nodes_.end() ? nullptr : &found->objects;
    }

    void insert(const Key &key, DetachedTerm object) override {
        // A key after the last one goes to the end without a search: keys often arrive in order (ETS tree keys).
        const auto beyond = !nodes_.empty() && nodes_.key_comp()(*nodes_.rbegin(), key);
        const auto at = beyond ? nodes_.end() : nodes_.lower_bound(key);
        if (at != nodes_.end() && !nodes_.key_comp()(key, *at)) {
            // An equal key: the new object replaces the old one, its key too, in the same place of the order.
            replace_front(*at, std::move(object));
            return;
        }
        Node node;
        node.objects.push_back(std::move(object));
        node.key = key_of(node.objects.front().word(), nodes_.key_comp().keypos);
        added(node.objects.front());
        nodes_.insert(at, std::move(node));
    }

    void replace(const Key &key, DetachedTerm object) override { replace_front(*nodes_.find(key), std::move(object)); }

    bool erase(const Key &key) override {
        const auto found = nodes_.find(key);
        if (found == nodes_.end()) {
            return false;
        }
        removed(found->objects.front());
        nodes_.erase(found);
        return true;
    }

    void erase_object(const Key &key, Word object) override {
        const auto found = nodes_.find(key);
        if (found != nodes_.end() && same_object(found->objects.front().word(), object)) {
            removed(found->objects.front());
            nodes_.erase(found);
        }
    }

    void clear() override {
        for (const auto &node : nodes_) {
            removed(node.objects.front());
        }
        nodes_.clear();
    }

    const Objects *first() const override { return nodes_.empty() ? nullptr : &nodes_.begin()->objects; }

    const Objects *last() const override { return nodes_.empty() ? nullptr : &nodes_.rbegin()->objects; }

    Step next(const Key &key) const override {
        const auto after = nodes_.upper_bound(key);
        return {.objects = after == nodes_.end() ? nullptr : &after->objects};
    }

    Step prev(const Key &key) const override {
        const auto at = nodes_.lower_bound(key);
        return {.objects = at == nodes_.begin() ? nullptr : &std::prev(at)->objects};
    }

    void each(const std::function<void(const Objects &)> &visit) const override {
        for (const auto &node : nodes_) {
            visit(node.objects);
        }
    }

    std::size_t slots() const override { return nodes_.size(); }

    void slot(std::size_t index, SlotObjects &objects) const override {
        objects.push_back(std::next(nodes_.begin(), static_cast<std::ptrdiff_t>(index))->objects.front().word());
    }

    std::size_t edit(const Key *only, const EditDecision &decide) override {
        std::size_t changed = 0;
        auto at = only != nullptr ? nodes_.find(*only) : nodes_.begin();
        const auto end = only != nullptr && at != nodes_.end() ? std::next(at) : nodes_.end();
        while (at != end) {
            auto edit = decide(at->objects.front().word());
            if (edit.action == Edit::Action::keep) {
                ++at;
                continue;
            }
            ++changed;
            if (edit.action == Edit::Action::replace) {
                replace_front(*at, std::move(edit.replacement));
                ++at;
            } else {
                removed(at->objects.front());
                at = nodes_.erase(at);
            }
        }
        return changed;
    }

    bool shed(std::size_t &budget) override {
        for (; budget > 0 && !nodes_.empty(); --budget) {
            nodes_.erase(nodes_.begin());
        }
        return nodes_.empty();
    }

    void fix() override {}

    void unfix() override {}

  private:
    // One key's object. Replacing it with an object of an equal key keeps the node's place in the order.
    struct Node {
        mutable Objects objects;
        // The key word of the object, kept beside it: a comparison on the way down the tree then reads the node
        // alone, not the object's cell too (ETS tree keys).
        mutable Word key = 0;
    };

    // Term order of node keys, looked up by Key too.
    struct Order {
        using is_transparent = void;
        std::size_t keypos;

        bool operator()(const Node &left, const Node &right) const noexcept {
            return key_order(left.key, right.key) < 0;
        }

        bool operator()(const Node &left, const Key &right) const noexcept {
            return key_order(left.key, right.word) < 0;
        }

        bool operator()(const Key &left, const Node &right) const noexcept {
            return key_order(left.word, right.key) < 0;
        }
    };

    void replace_front(const Node &node, DetachedTerm object) {
        auto &front = node.objects.front();
        removed(front);
        front = std::move(object);
        node.key = key_of(front.word(), nodes_.key_comp().keypos);
        added(front);
    }

    std::set<Node, Order> nodes_;
};
} // namespace

std::unique_ptr<Index> tree_index(std::size_t keypos) { return std::make_unique<TreeIndex>(keypos); }
} // namespace clause::runtime::detail::ets
