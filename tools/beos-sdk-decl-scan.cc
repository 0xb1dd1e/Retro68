/* GCC plugin used by the BeOS SDK prepass to enumerate declarations as seen
   by the exact cross compiler.  Its output is generated locally with the SDK. */
#include "gcc-plugin.h"
#include "plugin-version.h"

#include "cp/cp-tree.h"
#include "input.h"
#include "tree.h"
#include "tree-iterator.h"

#include <cstdio>
#include <set>
#include <string>

int plugin_is_GPL_compatible;

static FILE *output_file;
static std::set<std::string> emitted;

static std::string clean_field(const char *value)
{
    std::string result = value ? value : "";
    for (char &character : result)
        if (character == '\t' || character == '\n' || character == '\r')
            character = ' ';
    return result;
}

static void emit_declaration(tree declaration)
{
    if (!declaration || !DECL_P(declaration)
        || (TREE_CODE(declaration) != FUNCTION_DECL
            && TREE_CODE(declaration) != VAR_DECL)
        || !TREE_PUBLIC(declaration)
        || DECL_ARTIFICIAL(declaration))
        return;

    if (TREE_CODE(declaration) == FUNCTION_DECL
        && (DECL_THUNK_P(declaration) || DECL_CLONED_FUNCTION_P(declaration)
            || DECL_PURE_VIRTUAL_P(declaration)))
        return;
    if (TREE_CODE(declaration) == VAR_DECL && !DECL_EXTERNAL(declaration))
        return;

    location_t source_location = DECL_SOURCE_LOCATION(declaration);
    if (from_macro_expansion_at(source_location))
        return;
    expanded_location location =
        expand_location_to_spelling_point(source_location);
    if (!location.file || location.line <= 0)
        return;

    tree assembler_name = DECL_ASSEMBLER_NAME(declaration);
    if (!assembler_name || TREE_CODE(assembler_name) != IDENTIFIER_NODE)
        return;
    const char *mangled = IDENTIFIER_POINTER(assembler_name);
    const char *kind = TREE_CODE(declaration) == FUNCTION_DECL ? "function" : "data";
    bool is_inline = TREE_CODE(declaration) == FUNCTION_DECL
                     && DECL_DECLARED_INLINE_P(declaration);
    bool has_body = TREE_CODE(declaration) == FUNCTION_DECL
                    && DECL_SAVED_TREE(declaration)
                    && DECL_SAVED_TREE(declaration) != error_mark_node;
    bool is_weak = DECL_WEAK(declaration);
    bool is_template = TREE_CODE(declaration) == FUNCTION_DECL
                       && DECL_TEMPLATE_INFO(declaration) != nullptr;

    std::string key = clean_field(location.file) + '\t'
                      + std::to_string(location.line) + '\t'
                      + std::to_string(location.column) + '\t' + mangled;
    if (!emitted.insert(key).second)
        return;

    std::fprintf(output_file, "%s\t%s\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%s\n",
                 clean_field(location.file).c_str(), kind, location.line,
                 location.column, DECL_EXTERNAL(declaration), is_inline,
                 has_body, is_weak, is_template,
                 mangled);
}

static void finish_declaration(void *gcc_data, void *)
{
    emit_declaration(static_cast<tree>(gcc_data));
}

static void finish_type(void *gcc_data, void *)
{
    tree type = static_cast<tree>(gcc_data);
    if (!type || (TREE_CODE(type) != RECORD_TYPE && TREE_CODE(type) != UNION_TYPE))
        return;
    for (tree field = TYPE_FIELDS(type); field; field = DECL_CHAIN(field))
        if (TREE_CODE(field) == FUNCTION_DECL)
            emit_declaration(field);
}

static void pre_genericize_function(void *gcc_data, void *)
{
    emit_declaration(static_cast<tree>(gcc_data));
}

int plugin_init(struct plugin_name_args *plugin_info,
                struct plugin_gcc_version *version)
{
    if (!plugin_default_version_check(version, &gcc_version))
        return 1;

    for (int index = 0; index < plugin_info->argc; ++index)
        if (std::string(plugin_info->argv[index].key) == "output")
            output_file = std::fopen(plugin_info->argv[index].value, "a");

    if (!output_file)
        return 1;

    register_callback(plugin_info->base_name, PLUGIN_FINISH_DECL,
                      finish_declaration, nullptr);
    register_callback(plugin_info->base_name, PLUGIN_FINISH_TYPE,
                      finish_type, nullptr);
    register_callback(plugin_info->base_name, PLUGIN_PRE_GENERICIZE,
                      pre_genericize_function, nullptr);
    register_callback(plugin_info->base_name, PLUGIN_FINISH,
                      [](void *, void *) { if (output_file) std::fclose(output_file); },
                      nullptr);
    return 0;
}
