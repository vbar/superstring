#include "gensufftree.hh"
#include "trace.hh"

#include <sstream>
#include <stdexcept>

#include <assert.h>

#define TRACE_debug 1
#define TRACE_lookup 0

using std::runtime_error;

// end of a leaf edge which is still growing (i.e. belongs to the
// string currently being inserted)
static const size_t OPEN = static_cast<size_t>(-1);

GenSuffTree::Node::Node(TStringIndex str, size_t start, size_t end,
    Node *parent):
    str(str),
    start(start),
    end(end),
    depth(0),
    parent(parent),
    link(0)
{
}

GenSuffTree::GenSuffTree():
    liveSet(1, false),
    cursors(1, static_cast<Node *>(0)),
    excluded(1, 0)
{
    root = new_node(0, 0, 0, 0);
}

TStringIndex GenSuffTree::get_size() const
{
    return strings.last_idx();
}

TString GenSuffTree::get(TStringIndex i) const
{
    return strings.at(i);
}

void GenSuffTree::add(const TString &s)
{
    if (contains(s)) {
        return;
    }

    strings.add(s);
    TStringIndex k = strings.last_idx();
    liveSet.push_back(true);
    cursors.push_back(0);
    excluded.push_back(0);
    assert(liveSet.size() == static_cast<size_t>(k) + 1);

    insert(k);
}

TLookupResult GenSuffTree::lookup(TStringIndex i, TStringIndex j)
{
    TRACE2(lookup, "enter GenSuffTree::lookup(" << i << ", " << j << ')');
    assert(i);
    assert(j);

    // monotonicity makes it safe to resume from where the previous
    // lookup ended: every entry below it was either deleted or
    // excluded, and the old exclusion has been deleted since
    assert(!excluded[i] || (excluded[i] == j) || !is_live(excluded[i]));
    excluded[i] = j;

    Node *node = cursors[i];
    if (!node) {
        node = probe(i);
    }

    while (true) {
        TEnds::iterator it = node->ends.begin();
	while (it != node->ends.end()) {
	    if (!is_live(*it)) {
	        it = node->ends.erase(it);
	    } else if (*it != j) {
		cursors[i] = node;
		TRACE2(lookup, "found [" << node->depth << ", " << *it << ']');
		return TLookupResult(static_cast<TStringIndex>(node->depth),
		    *it);
	    } else {
	        ++it;
	    }
	}

	Node *parent = node->parent;
	prune(node);

	// the root has the empty suffix of every string
	if (!parent) {
	    throw runtime_error("lookup in tree w/ less than 2 live strings");
	}

	node = parent;
    }
}

void GenSuffTree::del(TStringIndex i)
{
    assert(i);
    TRACE2(debug, "enter GenSuffTree::del(" << i << ')');

    liveSet[i] = false;
}

void GenSuffTree::dump()
{
    TStringIndex sz = get_size();
    for (TStringIndex i = 1; i <= sz; ++i) {
        TRACE2(debug, i << ": " << get(i));
    }

    dump_node(root, 0);
}

GenSuffTree::Node *GenSuffTree::new_node(TStringIndex str, size_t start,
    size_t end, Node *parent)
{
    nodes.push_back(Node(str, start, end, parent));
    return &(nodes.back());
}

unsigned char GenSuffTree::label_at(const Node *node, size_t offset) const
{
    assert(node->str);
    return strings.at(node->str)[node->start + offset];
}

size_t GenSuffTree::edge_length(const Node *node, size_t pos) const
{
    return ((node->end == OPEN) ? (pos + 1) : node->end) - node->start;
}

GenSuffTree::Node *GenSuffTree::split(Node *node, size_t offset)
{
    Node *parent = node->parent;
    assert(parent);
    assert(offset);

    Node *mid = new_node(node->str, node->start, node->start + offset,
	parent);
    mid->depth = parent->depth + offset;
    parent->children[label_at(node, 0)] = mid;

    node->start += offset;
    node->parent = mid;
    mid->children[label_at(node, 0)] = node;

    return mid;
}

bool GenSuffTree::contains(const TString &s) const
{
    const Node *node = root;
    size_t done = 0;
    while (done < s.length()) {
        TChildren::const_iterator it = node->children.find(s[done]);
	if (it == node->children.end()) {
	    return false;
	}

	node = it->second;
	size_t edge_len = node->end - node->start;
	for (size_t o = 0; (o < edge_len) && (done < s.length()); ++o, ++done) {
	    if (label_at(node, o) != static_cast<unsigned char>(s[done])) {
	        return false;
	    }
	}
    }

    return true;
}

// Ukkonen's online construction, which builds the same tree as
// McCreight's algorithm used in the paper, extended to multiple
// strings: the position after the end of string k works as a
// terminator unique to that string, but instead of hanging a leaf on
// each suffix still implicit at that point, k is added to the list
// of the (possibly newly split) node where the suffix ends.
void GenSuffTree::insert(TStringIndex k)
{
    const TString &s = strings.at(k);
    size_t len = s.length();

    // nodes where the suffixes of s end, in order of decreasing
    // length - first the leaves, then the nodes reached in the
    // terminator phase (ending with the root)
    std::vector<Node *> suffix_nodes;
    Node *active_node = root;
    size_t active_edge = 0;
    size_t active_length = 0;
    size_t remainder = 0;

    for (size_t pos = 0; pos <= len; ++pos) {
        bool term = (pos == len);
	unsigned char c = term ? 0 : s[pos];
	Node *last_new = 0;
	++remainder;
	while (remainder) {
	    if (!active_length) {
	        active_edge = pos;
	        if (last_new) {
		    last_new->link = active_node;
		    last_new = 0;
		}

	        if (term) {
		    suffix_nodes.push_back(active_node);
		} else {
		    TChildren::iterator it = active_node->children.find(c);
		    if (it != active_node->children.end()) {
			++active_length;
			break;
		    }

		    Node *leaf = new_node(k, pos, OPEN, active_node);
		    active_node->children[c] = leaf;
		    suffix_nodes.push_back(leaf);
		}
	    } else {
	        TChildren::iterator it = active_node->children.find(
		    s[active_edge]);
		assert(it != active_node->children.end());
		Node *next = it->second;
		size_t edge_len = edge_length(next, pos);
		if (active_length >= edge_len) {
		    active_edge += edge_len;
		    active_length -= edge_len;
		    active_node = next;
		    continue;
		}

		if (!term && (label_at(next, active_length) == c)) {
		    // a node created in this phase would need a suffix
		    // link into the middle of an edge
		    assert(!last_new);
		    ++active_length;
		    break;
		}

		Node *mid = split(next, active_length);
		if (last_new) {
		    last_new->link = mid;
		}

		last_new = mid;

		if (term) {
		    suffix_nodes.push_back(mid);
		} else {
		    Node *leaf = new_node(k, pos, OPEN, mid);
		    mid->children[c] = leaf;
		    suffix_nodes.push_back(leaf);
		}
	    }

	    --remainder;
	    if ((active_node == root) && active_length) {
	        --active_length;
		active_edge = pos - remainder + 1;
	    } else {
		assert((active_node == root) || active_node->link);
	        active_node = (active_node == root) ? root : active_node->link;
	    }
	}
    }

    assert(!remainder);
    assert(suffix_nodes.size() == len + 1);
    assert(suffix_nodes.back() == root);

    for (size_t i = 0; i <= len; ++i) {
        Node *node = suffix_nodes[i];
	if (node->end == OPEN) {
	    node->end = len;
	    node->depth = node->parent->depth + (len - node->start);

	    // Ukkonen's algorithm doesn't need suffix links of leaves,
	    // but here the leaf may get children when inserting the
	    // next strings
	    node->link = suffix_nodes[i + 1];
	}

	assert(node->depth == len - i);

	// newest strings first - which of equally long matches is
	// returned doesn't matter for the algorithm, but this order
	// reproduces the results originally obtained with libstree
	node->ends.push_front(k);
    }
}

GenSuffTree::Node *GenSuffTree::probe(TStringIndex i) const
{
    const TString &s = strings.at(i);
    Node *node = root;
    size_t done = 0;
    while (done < s.length()) {
        TChildren::const_iterator it = node->children.find(s[done]);
	if (it == node->children.end()) {
	    break;
	}

	Node *next = it->second;
	size_t edge_len = next->end - next->start;
	if (s.compare(done, edge_len, strings.at(next->str), next->start,
		edge_len)) {
	    break;
	}

	node = next;
	done += edge_len;
    }

    assert(node->depth == done);
    return node;
}

void GenSuffTree::prune(Node *node)
{
    if ((node == root) || !node->ends.empty() || !node->children.empty()) {
        return;
    }

    TChildren &siblings = node->parent->children;
    TChildren::iterator it = siblings.find(label_at(node, 0));
    if ((it != siblings.end()) && (it->second == node)) {
        TRACE2(lookup, "removing node at depth " << node->depth);
        siblings.erase(it);
    }
}

void GenSuffTree::dump_node(const Node *node, unsigned level) const
{
    std::ostringstream os;
    os << TString(2 * level, ' ');
    if (node->str) {
        os << '\'' << strings.at(node->str).substr(node->start,
	    node->end - node->start) << "' ";
    }

    os << '(' << node->depth << ')';
    for (TEnds::const_iterator it = node->ends.begin();
	it != node->ends.end();
	++it) {
        os << ' ' << *it;
    }

    TRACE2(debug, os.str());

    for (TChildren::const_iterator it = node->children.begin();
	it != node->children.end();
	++it) {
        dump_node(it->second, level + 1);
    }
}
