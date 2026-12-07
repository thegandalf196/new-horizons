"""Regression cases for the forward-declaration class-key guard."""

from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "CI"))

from check_class_key_mismatches import find_mismatches, main

BONUS = """VCMI_LIB_NAMESPACE_BEGIN
struct DLL_LINKAGE Bonus final : public Serializeable
{
	int val;
};
VCMI_LIB_NAMESPACE_END
"""


def locations(sources):
    return [message.split(": ", 1)[0] for message in find_mismatches(sources)]


class ClassKeyMismatchTest(unittest.TestCase):
    def test_forward_declaration_with_other_key_is_rejected(self):
        header = "VCMI_LIB_NAMESPACE_BEGIN\nclass Bonus;\nstruct Bonus;\nVCMI_LIB_NAMESPACE_END\n"
        messages = find_mismatches({"lib/bonuses/Bonus.h": BONUS, "lib/Use.h": header})
        self.assertEqual(len(messages), 1)
        self.assertTrue(messages[0].startswith(
            "lib/Use.h:2: forward uses 'class Bonus' but lib/bonuses/Bonus.h:2 defines 'struct Bonus'"))

    def test_template_forward_declaration_is_compared(self):
        sources = {
            "lib/Box.h": "template<typename T> class Box { T value; };",
            "lib/Use.h": "template<typename T> struct Box;",
        }
        self.assertEqual(locations(sources), ["lib/Use.h:1"])

    def test_nested_forward_declaration_ignores_namespace_type(self):
        sources = {
            "lib/battle/Batch.h": "namespace battle { class Batch { struct Peer { int id; }; }; }",
            "lib/battle/Data.h": "namespace battle { struct Data { class Peer; std::shared_ptr<Peer> peer; }; }",
            "lib/battle/Data.cpp": "namespace battle { class Data::Peer { int id; }; }",
            "lib/Group.cpp": "namespace { struct Group { int size; }; }",
            "AI/View.h": "namespace forecast { class View { class Group; }; }",
        }
        self.assertEqual(locations(sources), [])

    def test_nested_forward_declaration_is_compared_with_nested_definition(self):
        sources = {
            "AI/View.h": "namespace forecast { class View { class Group; }; }",
            "AI/ViewInternal.h": "namespace forecast { struct View::Group { int size; }; }",
        }
        self.assertEqual(locations(sources), ["AI/View.h:1"])

    def test_same_name_in_other_namespace_does_not_collide(self):
        sources = {
            "lib/rmg/Zone.h": "namespace rmg { struct Zone { int id; }; }",
            "client/Zone.h": "class Zone { int id; };",
            "client/Use.h": "class Zone;\nnamespace rmg { class Zone; }\n",
        }
        self.assertEqual(locations(sources), ["client/Use.h:2"])

    def test_friend_and_specialization_keys_are_compared(self):
        sources = {
            "lib/Bonus.h": BONUS,
            "lib/Holder.h": """template<typename T> struct Codec;
template<typename T> struct Codec { };
class Holder
{
	friend class Bonus;
	friend struct Codec<int>;
	class Inner;
	friend struct Inner;
};
template<> class Codec<int> { };
template class Codec<double>;
""",
            "lib/Holder.cpp": "class Holder::Inner { };",
        }
        self.assertEqual(locations(sources), ["lib/Holder.h:5", "lib/Holder.h:8", "lib/Holder.h:10",
                                              "lib/Holder.h:11"])

    def test_elaborated_uses_and_function_bodies_are_ignored(self):
        sources = {
            "lib/Bonus.h": BONUS,
            "lib/Use.cpp": """// class Bonus;
const char * text = "class Bonus;";
void apply(class Bonus * bonus);
enum class Bonus2;
typedef struct stat stat_t;
void f()
{
	class Bonus;
}
""",
        }
        self.assertEqual(locations(sources), [])

    def test_repository_has_no_mismatches(self):
        self.assertEqual(main(), 0)


if __name__ == "__main__":
    unittest.main()
