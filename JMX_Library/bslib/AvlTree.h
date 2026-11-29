#pragma once

// Native File: JMX_Library/bslib/AvlTree.h
// RTTI Classes:
//   CAvlTree<Key, Value>       (VTable VA: 0x00DD2BDC, 0x00DE4A5C, 0x00DE4A64, 0x00DE4A6C)
//   fast_map<Key, Value>       (VTable VA: 0x00DD2BF4)
//   fast_multi_map<Key, Value> (VTable VA: 0x00DD2C68)
//   fast_set<Key>              (VTable VA: 0x00DE4AB8)

#include <cstddef>
#include <cstdint>
#include <functional>
#include <new>

template <typename Key, typename Value>
struct CAvlNode {
    CAvlNode* parent{nullptr};
    CAvlNode* left{nullptr};
    CAvlNode* right{nullptr};
    uint32_t  height{0};
    int8_t    balanceFactor{0};
    Key       key{};
    Value     value{};
};

template <typename Key>
struct CAvlNode<Key, void> {
    CAvlNode* parent{nullptr};
    CAvlNode* left{nullptr};
    CAvlNode* right{nullptr};
    uint32_t  height{0};
    int8_t    balanceFactor{0};
    Key       key{};
};

template <typename Key, typename Value = unsigned char>
class CAvlTree {
public:
    using NodeType = CAvlNode<Key, Value>;

    struct Iterator {
        NodeType* node{nullptr};

        bool operator==(const Iterator& other) const noexcept { return node == other.node; }
        bool operator!=(const Iterator& other) const noexcept { return node != other.node; }
        NodeType* operator->() const noexcept { return node; }
        NodeType& operator*() const noexcept { return *node; }
    };

    // VA: 0x00DD2BDC / 0x008369A0 / 0x009F7420 / 0x009F7450 / 0x009F7480
    explicit CAvlTree(bool allowDuplicates = false) noexcept
        : m_allowDuplicates(allowDuplicates ? 1 : 0) {}

    virtual ~CAvlTree() {
        FreePool();
    }

    // VA: 0x009F7200 / 0x009F72E0 / 0x009F7370 / 0x008367A0
    void Reserve(size_t capacity) {
        FreePool();
        if (capacity == 0) {
            return;
        }
        m_capacity = capacity;
        m_pool     = static_cast<NodeType*>(::operator new(sizeof(NodeType) * capacity));
        m_nextFree = m_pool;
        m_size     = 0;
        m_root     = nullptr;
    }

    void Clear() noexcept {
        m_nextFree = m_pool;
        m_size     = 0;
        m_root     = nullptr;
    }

    [[nodiscard]] size_t Size() const noexcept { return m_size; }
    [[nodiscard]] size_t Capacity() const noexcept { return m_capacity; }
    [[nodiscard]] bool   Empty() const noexcept { return m_size == 0; }
    [[nodiscard]] NodeType* Root() const noexcept { return m_root; }
    [[nodiscard]] NodeType* EndNode() const noexcept { return m_end; }

    // VA: 0x009F7260 (returns best matching/bounding node, or EndNode if tree empty)
    [[nodiscard]] Iterator FindBound(const Key& key) const noexcept {
        NodeType* cur = m_root;
        if (!cur) {
            return Iterator{m_end};
        }
        while (true) {
            NodeType* next = nullptr;
            if (key >= cur->key) {
                if (key <= cur->key) {
                    break;
                }
                next = cur->right;
            } else {
                next = cur->left;
            }
            if (!next) {
                break;
            }
            cur = next;
        }
        return Iterator{cur};
    }

    [[nodiscard]] NodeType* FindExact(const Key& key) const noexcept {
        NodeType* cur = m_root;
        while (cur) {
            if (key < cur->key) {
                cur = cur->left;
            } else if (key > cur->key) {
                cur = cur->right;
            } else {
                return cur;
            }
        }
        return nullptr;
    }

    // VA: 0x009FC330 (in-order 0-based index of target node, or -1 if absent)
    [[nodiscard]] ptrdiff_t IndexOfNode(const NodeType* target) const noexcept {
        NodeType* cur = m_root;
        ptrdiff_t idx = 0;
        if (cur) {
            while (cur->left) {
                cur = cur->left;
            }
        }
        if (cur == m_end) {
            return -1;
        }
        while (cur != target) {
            cur = NextInOrder(cur);
            ++idx;
            if (cur == m_end) {
                return -1;
            }
        }
        return idx;
    }

    // VA: 0x009FEB90
    NodeType* Insert(const Key& key, const Value& value = Value{}) {
        if (!m_root) {
            NodeType* n = AllocNode();
            if (!n) {
                return nullptr;
            }
            new (n) NodeType{};
            n->key    = key;
            n->value  = value;
            m_root    = n;
            return n;
        }

        NodeType* cur = m_root;
        bool insertLeft = false;
        while (true) {
            if (key > cur->key) {
                if (!cur->right) {
                    insertLeft = false;
                    break;
                }
                cur = cur->right;
            } else {
                if (key == cur->key && m_allowDuplicates == 0) {
                    return nullptr;
                }
                if (!cur->left) {
                    insertLeft = true;
                    break;
                }
                cur = cur->left;
            }
        }

        NodeType* n = AllocNode();
        if (!n) {
            return nullptr;
        }
        new (n) NodeType{};
        n->parent = cur;
        n->key    = key;
        n->value  = value;
        if (insertLeft) {
            cur->left = n;
        } else {
            cur->right = n;
        }

        RebalanceAfterInsert(cur, insertLeft);
        return n;
    }

    // Traverse helpers matching in-order walk seen at 0x009FC35A..0x009FC38B
    [[nodiscard]] NodeType* BeginInOrder() const noexcept {
        NodeType* cur = m_root;
        if (!cur) {
            return m_end;
        }
        while (cur->left) {
            cur = cur->left;
        }
        return cur;
    }

    [[nodiscard]] NodeType* NextInOrder(NodeType* cur) const noexcept {
        if (!cur || cur == m_end) {
            return m_end;
        }
        if (cur->right) {
            NodeType* nxt = cur->right;
            while (nxt->left) {
                nxt = nxt->left;
            }
            return nxt;
        }
        NodeType* p = cur->parent;
        while (p && cur != p->left) {
            cur = p;
            p   = p->parent;
        }
        return p ? p : m_end;
    }

protected:
    // VA: 0x009F8340
    NodeType* AllocNode() noexcept {
        if (!m_pool || m_nextFree >= m_pool + m_capacity) {
            return nullptr;
        }
        NodeType* res = m_nextFree;
        ++m_size;
        ++m_nextFree;
        return res;
    }

    void FreePool() noexcept {
        if (m_pool) {
            ::operator delete(m_pool);
            m_pool = nullptr;
        }
        m_nextFree = nullptr;
        m_capacity = 0;
        m_size     = 0;
        m_root     = nullptr;
    }

    // VA: 0x009F88F0 (LL rotation)
    int RotateLL(NodeType* a2) noexcept {
        NodeType* leftChild = a2->left;
        NodeType* lrChild   = leftChild->right;
        NodeType* parent    = a2->parent;
        if (parent) {
            if (parent->left == a2) {
                parent->left = leftChild;
            } else {
                parent->right = leftChild;
            }
        } else {
            m_root = leftChild;
        }

        leftChild->parent = parent;
        leftChild->right  = a2;
        a2->parent        = leftChild;
        a2->left          = lrChild;
        UpdateHeightAndBalance(a2);
        if (lrChild) {
            lrChild->parent = a2;
        }
        UpdateHeightAndBalance(leftChild);
        return 1;
    }

    // VA: 0x009F89A0 (LR double rotation)
    int RotateLR(NodeType* a2) noexcept {
        NodeType* parent = a2->parent;
        NodeType* b      = a2->left;
        NodeType* c      = b->right;
        NodeType* cl     = c->left;
        NodeType* cr     = c->right;

        if (parent) {
            if (parent->left == a2) {
                parent->left = c;
            } else {
                parent->right = c;
            }
        } else {
            m_root = c;
        }

        c->parent  = parent;
        c->left    = b;
        c->right   = a2;
        a2->parent = c;
        b->parent  = c;
        a2->left   = cr;
        if (cr) {
            cr->parent = a2;
        }
        b->right = cl;
        if (cl) {
            cl->parent = b;
        }

        UpdateHeightAndBalance(b);
        UpdateHeightAndBalance(a2);
        UpdateHeightAndBalance(c);
        return 1;
    }

    // VA: 0x009F8AC0 (RL double rotation)
    int RotateRL(NodeType* a2) noexcept {
        NodeType* parent = a2->parent;
        NodeType* b      = a2->right;
        NodeType* c      = b->left;
        NodeType* cl     = c->left;
        NodeType* cr     = c->right;

        if (parent) {
            if (parent->left == a2) {
                parent->left = c;
            } else {
                parent->right = c;
            }
        } else {
            m_root = c;
        }

        c->parent  = parent;
        c->left    = a2;
        c->right   = b;
        b->parent  = c;
        a2->parent = c;
        a2->right  = cl;
        if (cl) {
            cl->parent = a2;
        }
        b->left = cr;
        if (cr) {
            cr->parent = b;
        }

        UpdateHeightAndBalance(a2);
        UpdateHeightAndBalance(b);
        UpdateHeightAndBalance(c);
        return 1;
    }

    // VA: 0x009F8BF0 (RR rotation)
    int RotateRR(NodeType* a2) noexcept {
        NodeType* parent     = a2->parent;
        NodeType* rightChild = a2->right;
        NodeType* rlChild    = rightChild->left;
        if (parent) {
            if (parent->left == a2) {
                parent->left = rightChild;
            } else {
                parent->right = rightChild;
            }
        } else {
            m_root = rightChild;
        }

        rightChild->parent = parent;
        rightChild->left   = a2;
        a2->parent         = rightChild;
        a2->right          = rlChild;
        if (rlChild) {
            rlChild->parent = a2;
        }
        UpdateHeightAndBalance(a2);
        UpdateHeightAndBalance(rightChild);
        return 1;
    }

    static void UpdateHeightAndBalance(NodeType* n) noexcept {
        const uint32_t lh = n->left ? (n->left->height + 1u) : 0u;
        const uint32_t rh = n->right ? (n->right->height + 1u) : 0u;
        n->height        = (lh >= rh) ? lh : rh;
        n->balanceFactor = static_cast<int8_t>(static_cast<int>(lh) - static_cast<int>(rh));
    }

    // Rebalance direction codes 1..6 matching sub_9FEB90 / sub_9FCD60
    void RebalanceAfterInsert(NodeType* p, bool fromLeft) noexcept {
        uint32_t stepHeight = 1;
        uint32_t dir        = fromLeft ? 1u : 4u;
        while (p) {
            switch (dir) {
                case 1u:
                    ++p->balanceFactor;
                    break;
                case 2u:
                    if (p->balanceFactor == 1) {
                        RotateLR(p);
                        return;
                    }
                    ++p->balanceFactor;
                    break;
                case 3u:
                    if (p->balanceFactor == 1) {
                        RotateLL(p);
                        return;
                    }
                    ++p->balanceFactor;
                    break;
                case 4u:
                    --p->balanceFactor;
                    break;
                case 5u:
                    if (p->balanceFactor == -1) {
                        RotateRL(p);
                        return;
                    }
                    --p->balanceFactor;
                    break;
                case 6u:
                    if (p->balanceFactor == -1) {
                        RotateRR(p);
                        return;
                    }
                    --p->balanceFactor;
                    break;
                default:
                    break;
            }

            if (p->height >= stepHeight) {
                return;
            }
            NodeType* nextParent = p->parent;
            p->height            = stepHeight++;
            if (!nextParent) {
                return;
            }
            const bool isRight = (nextParent->left != p);
            dir = (dir >= 4u) ? (4u * (isRight ? 1u : 0u) + 2u) : (2u * (isRight ? 1u : 0u) + 3u);
            p   = nextParent;
        }
    }

    void*     m_allocator{nullptr};   // [1]
    NodeType* m_pool{nullptr};        // [2]
    NodeType* m_nextFree{nullptr};    // [3]
    size_t    m_capacity{0};          // [4]
    size_t    m_size{0};              // [5]
    int32_t   m_allowDuplicates{0};   // [6]
    NodeType* m_root{nullptr};        // [7]
    NodeType* m_end{nullptr};         // [8]
};

// VA: 0x00DD2BF4
template <typename Key, typename Value>
class fast_map : public CAvlTree<Key, Value> {
public:
    fast_map() noexcept : CAvlTree<Key, Value>(false) {}
    ~fast_map() override = default;
};

// VA: 0x00DD2C68
template <typename Key, typename Value>
class fast_multi_map : public CAvlTree<Key, Value> {
public:
    fast_multi_map() noexcept : CAvlTree<Key, Value>(true) {}
    ~fast_multi_map() override = default;
};

// VA: 0x00DE4AB8
template <typename Key>
class fast_set : public CAvlTree<Key, unsigned char> {
public:
    fast_set() noexcept : CAvlTree<Key, unsigned char>(false) {}
    ~fast_set() override = default;
};
