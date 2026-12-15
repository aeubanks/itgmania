#include "XmlFileUtil.h"

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "LuaManager.h"
#include "RageFile.h"
#include "RageUtil.h"
#include "XmlFile.h"
#include "XmlStream.h"
#include "global.h"

bool XmlFileUtil::LoadFromFileShowErrors(XNode& xml, RageFileBasic& f) {
  std::string error;
  std::string s;
  if (f.Read(s) == -1) {
    error = f.GetError();
  } else {
    Load(&xml, s, error);
  }
  if (error.empty()) {
    return true;
  }

  std::string warning = ssprintf("XML: LoadFromFile failed: %s", error.c_str());
  LuaHelpers::ReportScriptError(warning, "XML_PARSE_ERROR");
  return false;
}

bool XmlFileUtil::LoadFromFileShowErrors(XNode& xml, const std::string& file) {
  RageFile f;
  if (!f.Open(file, RageFile::READ)) {
    LuaHelpers::ReportScriptErrorFmt(
        "Couldn't open %s for reading: %s", file.c_str(), f.GetError().c_str());
    return false;
  }

  bool success = LoadFromFileShowErrors(xml, f);
  if (!success) {
    std::string warning =
        ssprintf("XML: LoadFromFile failed for file: %s", file.c_str());
    LuaHelpers::ReportScriptError(warning, "XML_PARSE_ERROR");
  }
  return success;
}

bool XmlFileUtil::LoadNode(XmlReader& reader, XNode& node) {
  node.Clear();
  node.SetName(std::string(reader.Name()));

  std::string_view attr_name;
  std::string_view attr_val;
  while (reader.NextAttribute(attr_name, attr_val)) {
    node.AppendAttr(std::string(attr_name), std::string(attr_val));
  }
  if (reader.HasError()) {
    return false;
  }

  if (!reader.EnterElement()) {
    return !reader.HasError();
  }

  std::string_view text;
  if (!reader.ReadLeadingText(text)) {
    return false;
  }
  if (node.GetAttr(XNode::kTextAttribute) == nullptr) {
    node.AppendAttr(XNode::kTextAttribute, std::string(text));
  }

  while (reader.NextChild()) {
    auto child = std::make_unique<XNode>();
    if (!LoadNode(reader, *child)) {
      return false;
    }
    node.AppendChild(child.release());
  }
  return !reader.HasError();
}

void XmlFileUtil::WriteNode(XmlWriter& writer, const XNode* node) {
  if (node == nullptr) {
    return;
  }

  writer.BeginElement(node->GetName());

  FOREACH_CONST_Attr(node, p) {
    if (p->first == XNode::kTextAttribute) {
      continue;
    }
    std::string attr;
    p->second->GetValue(attr);
    writer.Attr(p->first, attr);
  }

  FOREACH_CONST_Child(node, p) { WriteNode(writer, p); }

  const XNodeValue* text = node->GetAttr(XNode::kTextAttribute);
  if (text != nullptr) {
    std::string s;
    text->GetValue(s);
    writer.Text(s);
  }

  writer.EndElement();
}

void XmlFileUtil::Load(
    XNode* node, const std::string& xml, std::string& error_out) {
  node->Clear();
  XmlReader reader(xml);
  if (reader.NextRoot()) {
    LoadNode(reader, *node);
  }
  if (reader.HasError() && error_out.empty()) {
    error_out = reader.GetError();
  }
}

std::string XmlFileUtil::GetXML(const XNode* node) {
  XmlWriter writer(/*write_tabs=*/true);
  WriteNode(writer, node);
  return writer.TakeString();
}

bool XmlFileUtil::SaveToFile(
    const XNode* node, RageFileBasic& f, const std::string& stylesheet,
    bool write_tabs) {
  XmlWriter writer(f, write_tabs);
  writer.WriteHeader(stylesheet);
  WriteNode(writer, node);
  writer.WriteNewline();
  return writer.Flush();
}

bool XmlFileUtil::SaveToFile(
    const XNode* node, const std::string& file, const std::string& stylesheet,
    bool write_tabs) {
  RageFile f;
  if (!f.Open(file, RageFile::WRITE)) {
    LuaHelpers::ReportScriptErrorFmt(
        "Couldn't open %s for writing: %s", file.c_str(), f.GetError().c_str());
    return false;
  }

  return SaveToFile(node, f, stylesheet, write_tabs);
}

#include "LuaReference.h"
class XNodeLuaValue : public XNodeValue {
 public:
  LuaReference value_;
  XNodeValue* Copy() const { return new XNodeLuaValue(*this); }

  template <typename T>
  T GetValue() const {
    T val;
    GetValue(val);
    return val;
  }

  void GetValue(std::string& out) const;
  void GetValue(int& out) const;
  void GetValue(float& out) const;
  void GetValue(bool& out) const;
  void GetValue(unsigned& out) const;
  void PushValue(lua_State* L) const;

  void SetValue(const std::string& v);
  void SetValue(int v);
  void SetValue(float v);
  void SetValue(unsigned v);
  void SetValueFromStack(lua_State* L);
};

void XNodeLuaValue::PushValue(lua_State* L) const { value_.PushSelf(L); }

void XNodeLuaValue::GetValue(std::string& out) const {
  Lua* L = LUA->Get();
  PushValue(L);
  LuaHelpers::Pop(L, out);
  LUA->Release(L);
}
void XNodeLuaValue::GetValue(int& out) const {
  Lua* L = LUA->Get();
  PushValue(L);
  LuaHelpers::Pop(L, out);
  LUA->Release(L);
}
void XNodeLuaValue::GetValue(float& out) const {
  Lua* L = LUA->Get();
  PushValue(L);
  LuaHelpers::Pop(L, out);
  LUA->Release(L);
}
void XNodeLuaValue::GetValue(bool& out) const {
  Lua* L = LUA->Get();
  PushValue(L);
  LuaHelpers::Pop(L, out);
  LUA->Release(L);
}
void XNodeLuaValue::GetValue(unsigned& out) const {
  Lua* L = LUA->Get();
  PushValue(L);
  float val;
  LuaHelpers::Pop(L, val);
  out = unsigned(val);
  LUA->Release(L);
}

void XNodeLuaValue::SetValueFromStack(lua_State* L) { value_.SetFromStack(L); }

void XNodeLuaValue::SetValue(const std::string& v) {
  Lua* L = LUA->Get();
  LuaHelpers::Push(L, v);
  SetValueFromStack(L);
  LUA->Release(L);
}
void XNodeLuaValue::SetValue(int v) {
  Lua* L = LUA->Get();
  LuaHelpers::Push(L, v);
  SetValueFromStack(L);
  LUA->Release(L);
}
void XNodeLuaValue::SetValue(float v) {
  Lua* L = LUA->Get();
  LuaHelpers::Push(L, v);
  SetValueFromStack(L);
  LUA->Release(L);
}
void XNodeLuaValue::SetValue(unsigned v) {
  Lua* L = LUA->Get();
  LuaHelpers::Push(L, (float)v);
  SetValueFromStack(L);
  LUA->Release(L);
}

namespace {
XNodeValue* CompileXMLNodeValue(
    Lua* L, const std::string& name, const XNodeValue* value,
    const std::string& file) {
  std::string expression;
  value->GetValue(expression);

  if (EndsWith(name, "Command")) {
    // Use legacy parsing
    LuaHelpers::ParseCommandList(L, expression, file, true);
  } else if (expression.size() > 0 && expression[0] == '@') {
    // Lua expression
    expression.erase(0, 1);
    LuaHelpers::RunExpression(L, expression, file);
  } else {
    // This is a raw string.
    LuaHelpers::Push(L, expression);
  }

  XNodeLuaValue* ret = new XNodeLuaValue;
  ret->SetValueFromStack(L);
  return ret;
}
}  // namespace

void XmlFileUtil::AnnotateXNodeTree(XNode* node, const std::string& file) {
  std::string dir = Dirname(file);

  std::vector<XNode*> queue;
  queue.push_back(node);
  while (!queue.empty()) {
    node = queue.back();
    queue.pop_back();
    FOREACH_Child(node, child) queue.push_back(child);

    /* Source file, for error messages: */
    node->AppendAttr("_Source", file);

    /* Directory of caller, for relative paths: */
    node->AppendAttr("_Dir", dir);

    /* Note that this node came from a legacy XML file */
    node->AppendAttr("_LegacyXml", true);
  }
}

void XmlFileUtil::CompileXNodeTree(XNode* node, const std::string& file) {
  std::vector<XNode*> to_compile;
  to_compile.push_back(node);

  Lua* L = LUA->Get();
  while (to_compile.size()) {
    node = to_compile.back();
    to_compile.pop_back();
    FOREACH_Child(node, child) to_compile.push_back(child);

    FOREACH_Attr(node, attr) {
      XNodeValue* value =
          CompileXMLNodeValue(L, attr->first, attr->second, file);
      delete attr->second;
      attr->second = value;
    }
  }

  LUA->Release(L);
}

namespace {
XNode* XNodeFromTableRecursive(
    lua_State* L, const std::string& s_name, LuaReference& processed_tables) {
  XNode* node = new XNode(s_name);

  // Set the value of the node to the table.
  {
    XNodeLuaValue* value = new XNodeLuaValue;
    lua_pushvalue(L, -1);
    value->SetValueFromStack(L);
    node->AppendAttrFrom(XNode::kTextAttribute, value);
  }

  // Iterate over the table, pulling out attributes and tables to process.
  std::vector<std::string> node_names_to_add;
  std::vector<LuaReference> nodes_to_add;

  /* Add array elements first, in array order, so iterating over the XNode
   * keeps the array in order. */
  FOREACH_LUATABLEI(L, -1, i) {
    if (!lua_istable(L, -1)) {
      continue;
    }
    node_names_to_add.push_back(ssprintf("%i", i));
    nodes_to_add.push_back(LuaReference());
    nodes_to_add.back().SetFromStack(L);
  }

  int len = node_names_to_add.size();
  FOREACH_LUATABLE(L, -1) {
    // If this entry is a table, add it recursively.
    if (lua_istable(L, -2)) {
      if (lua_isnumber(L, -1)) {
        /* If this number is an integer, and between [1,iLen], then
         * we added this one already above. */
        lua_Number f = lua_tonumber(L, -1);
        int i;
        lua_number2int(i, f);
        if (i >= 1 && i <= len && float(i) == f) {
          continue;
        }
      }

      std::string n_name;
      LuaHelpers::Pop(L, n_name);
      node_names_to_add.push_back(n_name);
      nodes_to_add.push_back(LuaReference());
      nodes_to_add.back().SetFromStack(L);
      continue;
    }

    std::string n_name;
    LuaHelpers::Pop(L, n_name);

    // Otherwise, add an attribute.
    XNodeLuaValue* value = new XNodeLuaValue;
    value->SetValueFromStack(L);
    node->AppendAttrFrom(n_name, value);
  }
  lua_pop(L, 1);

  // Recursively process tables.
  for (size_t i = 0; i < nodes_to_add.size(); ++i) {
    const std::string& node_name = node_names_to_add[i];
    LuaReference& node_to_add = nodes_to_add[i];

    // Check if the table is on the stack.
    processed_tables.PushSelf(L);
    node_to_add.PushSelf(L);  // push table
    lua_gettable(L, -2);

    bool saw_this_table_already = !lua_isnil(L, -1);
    lua_pop(L, 2);  // pop lua_gettable result, ProcessedTables
    if (saw_this_table_already) {
      continue;
    }

    // Add the table to the stack.
    processed_tables.PushSelf(L);
    node_to_add.PushSelf(L);
    lua_pushboolean(L, true);
    lua_settable(L, -3);
    lua_pop(L, 1);  // pop ProcessedTables

    node_to_add.PushSelf(L);
    XNode* new_node = XNodeFromTableRecursive(L, node_name, processed_tables);
    if (new_node) {
      node->AppendChild(new_node);
    }

    // Remove the table from the stack.
    processed_tables.PushSelf(L);
    node_to_add.PushSelf(L);
    lua_pushnil(L);
    lua_settable(L, -3);
    lua_pop(L, 1);  // pop ProcessedTables
  }

  return node;
}

}  // namespace

/* Pop a table off of the stack, and return an XNode tree referring recursively
 * to entries in the table.
 *
 * The table may not contain table cycles; if a cycle is detected, only the
 * first table seen will have a corresponding XNode.
 *
 * Users of the resulting XNode may access the original table via PushValue. */
XNode* XmlFileUtil::XNodeFromTable(lua_State* L) {
  /* Maintain a set of references that we've created. Tables may loop; XNode
   * trees may not. If we encounter a cycle, skip creating an XNode for
   * that node. */
  LuaReference processed_tables;
  lua_newtable(L);
  processed_tables.SetFromStack(L);

  return XNodeFromTableRecursive(L, "Layer", processed_tables);
}

/* Move nodes from pFrom into pTo which don't already exist in pTo. For
 * efficiency, nodes will be moved, not copied, so pFrom will be modified.
 * On return, the contents of pFrom will be undefined and should be deleted. */
void XmlFileUtil::MergeIniUnder(XNode* from, XNode* to) {
  /* Batch up nodes to move, and do them all at once, to deal sanely
   * with the possibility of duplicate child names. */
  std::vector<XNodes::iterator> to_move;

  // Iterate over each section in pFrom.
  XNodes::iterator it = from->GetChildrenBegin();
  while (it != from->GetChildrenEnd()) {
    XNodes::iterator next = it;
    ++next;

    // If this node doesn't exist in pTo, just move the whole node.
    XNode* section_node = *it;
    XNode* child_node = to->GetChild(section_node->GetName());
    if (child_node == nullptr) {
      to_move.push_back(it);
    } else {
      FOREACH_Attr(section_node, it2) {
        // Don't overwrite existing nodes.
        child_node->AppendAttrFrom(it2->first, it2->second->Copy(), false);
      }
    }

    it = next;
  }

  /* Iterate in reverse, since erasing iterators will invalidate the
   * iterators after it. */
  for (int i = to_move.size() - 1; i >= 0; --i) {
    XNode* node = *to_move[i];
    from->RemoveChild(node, false);
    to->AppendChild(node);
  }
}

/*
 * (c) 2001-2006 Chris Danford, Glenn Maynard
 * All rights reserved.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the
 * "Software"), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish,
 * distribute, and/or sell copies of the Software, and to permit persons to
 * whom the Software is furnished to do so, provided that the above
 * copyright notice(s) and this permission notice appear in all copies of
 * the Software and that both the above copyright notice(s) and this
 * permission notice appear in supporting documentation.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
 * OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT OF
 * THIRD PARTY RIGHTS. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR HOLDERS
 * INCLUDED IN THIS NOTICE BE LIABLE FOR ANY CLAIM, OR ANY SPECIAL INDIRECT
 * OR CONSEQUENTIAL DAMAGES, OR ANY DAMAGES WHATSOEVER RESULTING FROM LOSS
 * OF USE, DATA OR PROFITS, WHETHER IN AN ACTION OF CONTRACT, NEGLIGENCE OR
 * OTHER TORTIOUS ACTION, ARISING OUT OF OR IN CONNECTION WITH THE USE OR
 * PERFORMANCE OF THIS SOFTWARE.
 */
