#ifndef gensufftree_hh
#define gensufftree_hh

#include <deque>
#include <list>
#include <map>
#include <utility>
#include <vector>

#include "bottom.hh"
#include "stringtable.hh"

typedef std::pair<TStringIndex, TStringIndex> TLookupResult;

// Generalized suffix tree, as described in section 3 of Turner's
// paper: a compacted trie of all suffixes of all strings, where each
// node has a list of the strings having a suffix ending at that
// node. The empty suffix of every string ends at the root, so the
// tree has m + n list entries in total. Deletion is lazy: deleted
// strings are only marked in a bit vector and removed from the lists
// when lookup comes across them.
//
// Strings must be added (in non-increasing length order, if the
// substring check in add is to work) before the first lookup.
class GenSuffTree
{
private:
    struct Node;

    typedef std::map<unsigned char, Node *> TChildren;
    typedef std::list<TStringIndex> TEnds;

    struct Node
    {
	// edge label leading to this node is strings.at(str)[start, end)
	TStringIndex str;
	size_t start;
	size_t end;

	// length of the string spelled from the root to this node
	size_t depth;

	Node *parent;
	Node *link;
	TChildren children;
	TEnds ends;

	Node(TStringIndex str, size_t start, size_t end, Node *parent);
    };

    typedef std::deque<Node> TNodes;
    typedef std::vector<bool> TLiveSet;
    typedef std::vector<Node *> TCursors;
    typedef std::vector<TStringIndex> TExcluded;

    StringTable strings;

    // owns all nodes, including those removed from the tree
    TNodes nodes;
    Node *root;

    // indexed by TStringIndex, item 0 unused
    TLiveSet liveSet;

    // node where the last lookup of the string ended (or 0 before
    // the first lookup)
    TCursors cursors;

    // exc parameter of the last lookup of the string (for checking
    // monotonicity)
    TExcluded excluded;

public:
    GenSuffTree();

    TStringIndex get_size() const;

    TString get(TStringIndex i) const;

    // ignores strings which are substrings of strings already added
    void add(const TString &s);

    // Returns the length of the longest prefix of string i which is
    // also a suffix of some live string other than j, and the index
    // of such a string (with length 0 when no non-empty overlap
    // exists). The sequence of lookups must be monotonic: when
    // string i is looked up with exclusion j and later with
    // exclusion k != j, j must be deleted in between.
    // May not be called on tree w/ less than 2 live strings.
    TLookupResult lookup(TStringIndex i, TStringIndex j);

    void del(TStringIndex i);

    void dump();

private:
    bool is_live(TStringIndex i) const;

    Node *new_node(TStringIndex str, size_t start, size_t end,
	Node *parent);

    unsigned char label_at(const Node *node, size_t offset) const;

    // pos is the position in the string currently being inserted,
    // needed for the length of its (still open) leaves
    size_t edge_length(const Node *node, size_t pos) const;

    // splits the edge leading to node at offset, returns the new
    // node inserted above node
    Node *split(Node *node, size_t offset);

    bool contains(const TString &s) const;

    void insert(TStringIndex k);

    // returns deepest node on the path of string i
    Node *probe(TStringIndex i) const;

    // removes node from its parent if it's useless
    void prune(Node *node);

    void dump_node(const Node *node, unsigned level) const;

    // not implemented
    GenSuffTree(const GenSuffTree &);
    GenSuffTree &operator=(const GenSuffTree &);
};

inline bool GenSuffTree::is_live(TStringIndex i) const
{
    return liveSet[i];
}

#endif
