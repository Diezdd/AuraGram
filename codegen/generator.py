import os
import re
from collections import defaultdict
from parser import parse_tl

SKIP_BUILTINS = {
    "int",
    "long",
    "double",
    "string",
    "bytes",
    "Bool",
    "true",
    "vector",
    "int128",
    "int256",
}

CPP_KEYWORDS = {
    "default",
    "delete",
    "private",
    "public",
    "static",
    "short",
    "class",
    "export",
    "long",
    "template",
    "alignas",
    "constexpr",
    "new",
    "friend",
    "inline",
    "operator",
    "signed",
    "unsigned",
    "virtual",
    "bool",
    "const",
    "namespace",
    "typename",
    "requires",
    "concept",
}


def sanitize_ident(name: str) -> str:
    safe = name.replace(".", "_").replace("<", "_").replace(">", "_").replace(" ", "_")
    if safe in CPP_KEYWORDS:
        safe += "_"
    return safe


def is_bare_concrete_type(tl_type: str) -> bool:
    if tl_type in ("int", "long", "double", "string", "bytes", "Bool", "true", "int128", "int256", "!X"):
        return False
    if tl_type.lower().startswith("vector<"):
        return False
    last_part = tl_type.split(".")[-1]
    return bool(last_part) and last_part[0].islower()


def map_tl_type_to_cpp(tl_type: str, base_iface: str) -> str:
    if tl_type == "int":
        return "int32_t"
    if tl_type == "long":
        return "int64_t"
    if tl_type == "double":
        return "double"
    if tl_type == "string":
        return "std::string"
    if tl_type == "bytes":
        return "std::vector<uint8_t>"
    if tl_type == "Bool":
        return "bool"
    if tl_type == "true":
        return "bool"
    if tl_type == "int128":
        return "std::array<uint8_t, 16>"
    if tl_type == "int256":
        return "std::array<uint8_t, 32>"
    if tl_type.startswith("!"):
        return f"std::shared_ptr<{base_iface}>"
    if tl_type.lower().startswith("vector<"):
        inner = tl_type[7:-1].strip()
        return f"std::vector<{map_tl_type_to_cpp(inner, base_iface)}>"
    if is_bare_concrete_type(tl_type):
        return sanitize_ident(tl_type)
    return f"std::shared_ptr<I{sanitize_ident(tl_type)}>"


def default_initializer(cpp_type: str) -> str:
    if cpp_type in ("int32_t", "uint32_t", "int64_t"):
        return " = 0"
    if cpp_type == "double":
        return " = 0.0"
    if cpp_type == "bool":
        return " = false"
    if cpp_type.startswith("std::array<"):
        return "{}"
    return ""


def parse_args(args_str: str, base_iface: str):
    if not args_str:
        return []
    args = []
    tokens = re.split(r"\s+", args_str.strip())

    for token in tokens:
        if token.startswith("{") and token.endswith("}"):
            continue
        if ":" not in token:
            continue

        name_raw, type_str = token.split(":", 1)
        name = name_raw + "_" if name_raw in CPP_KEYWORDS else name_raw

        if type_str == "#":
            args.append({
                "name": name,
                "cpp_type": "uint32_t",
                "is_flag": True,
                "is_conditional": False,
                "flag_var": None,
                "flag_index": None,
                "tl_type": "#",
            })
            continue

        is_conditional = False
        flag_var = None
        flag_index = None

        if "?" in type_str:
            flag_info, type_str = type_str.split("?", 1)
            if "." in flag_info:
                flag_var, bit_str = flag_info.split(".", 1)
                if flag_var in CPP_KEYWORDS:
                    flag_var += "_"
                flag_index = int(bit_str)
                is_conditional = True

        cpp_type = map_tl_type_to_cpp(type_str, base_iface)
        if is_conditional and type_str != "true":
            cpp_type = f"std::optional<{cpp_type}>"

        args.append({
            "name": name,
            "cpp_type": cpp_type,
            "is_flag": False,
            "is_conditional": is_conditional,
            "flag_var": flag_var,
            "flag_index": flag_index,
            "tl_type": type_str,
        })

    return args


def emit_write_expr(lines, indent: str, expr: str, tl_type: str, struct_name: str, field_name: str, base_iface: str, depth: int = 0):
    if tl_type == "int":
        lines.append(f"{indent}_ag_writer.write_int32({expr});")
    elif tl_type == "long":
        lines.append(f"{indent}_ag_writer.write_int64({expr});")
    elif tl_type == "double":
        lines.append(f"{indent}_ag_writer.write_double({expr});")
    elif tl_type == "string":
        lines.append(f"{indent}_ag_writer.write_string({expr});")
    elif tl_type == "bytes":
        lines.append(f"{indent}_ag_writer.write_bytes({expr});")
    elif tl_type == "Bool":
        lines.append(f"{indent}_ag_writer.write_bool({expr});")
    elif tl_type in ("int128", "int256"):
        lines.append(f"{indent}_ag_writer.write_fixed({expr});")
    elif tl_type.lower().startswith("vector<"):
        is_boxed = tl_type.startswith("Vector<")
        inner = tl_type[7:-1].strip()
        item_var = f"_ag_item_{depth}"
        if is_boxed:
            lines.append(f"{indent}_ag_writer.write_uint32(0x1cb5c415U);")
        lines.append(f"{indent}_ag_writer.write_int32(static_cast<int32_t>(({expr}).size()));")
        lines.append(f"{indent}for (const auto& {item_var} : {expr}) {{")
        emit_write_expr(lines, indent + "    ", item_var, inner, struct_name, field_name + " element", base_iface, depth + 1)
        lines.append(f"{indent}}}")
    elif is_bare_concrete_type(tl_type):
        lines.append(f"{indent}({expr}).serialize_body(_ag_writer);")
    else:
        lines.append(f"{indent}if (!({expr})) {{")
        lines.append(f'{indent}    throw std::invalid_argument("{struct_name}::{field_name} must not be null");')
        lines.append(f"{indent}}}")
        lines.append(f"{indent}({expr})->serialize(_ag_writer);")


def default_value_for_tl(tl_type: str, base_iface: str):
    if tl_type in ("int", "long"):
        return "0"
    if tl_type == "double":
        return "0.0"
    if tl_type == "Bool":
        return "false"
    if tl_type == "string":
        return "std::string{}"
    if tl_type == "bytes":
        return "std::vector<uint8_t>{}"
    if tl_type == "int128":
        return "std::array<uint8_t, 16>{}"
    if tl_type == "int256":
        return "std::array<uint8_t, 32>{}"
    if tl_type.lower().startswith("vector<"):
        return f"{map_tl_type_to_cpp(tl_type, base_iface)}{{}}"
    return None


def emit_read_expr(tl_type: str, base_iface: str) -> str:
    if tl_type == "int":
        return "_ag_reader.read_int32()"
    if tl_type == "long":
        return "_ag_reader.read_int64()"
    if tl_type == "double":
        return "_ag_reader.read_double()"
    if tl_type == "string":
        return "_ag_reader.read_string()"
    if tl_type == "bytes":
        return "_ag_reader.read_bytes()"
    if tl_type == "Bool":
        return "_ag_reader.read_bool()"
    if tl_type == "int128":
        return "_ag_reader.read_fixed<16>()"
    if tl_type == "int256":
        return "_ag_reader.read_fixed<32>()"
    if tl_type.startswith("!"):
        return f"{base_iface}::deserialize(_ag_reader)"
    return f"deserialize_as<I{sanitize_ident(tl_type)}>(_ag_reader)"


def emit_read_assign(lines, indent: str, target_expr: str, tl_type: str, base_iface: str, depth: int = 0):
    if tl_type.lower().startswith("vector<"):
        is_boxed = tl_type.startswith("Vector<")
        inner = tl_type[7:-1].strip()
        cpp_vec = map_tl_type_to_cpp(tl_type, base_iface)
        m_var = f"_ag_magic_{depth}"
        c_var = f"_ag_count_{depth}"
        t_var = f"_ag_tmp_{depth}"
        i_var = f"_ag_idx_{depth}"
        e_var = f"_ag_elem_{depth}"
        lines.append(f"{indent}{{")
        if is_boxed:
            lines.append(f"{indent}    const uint32_t {m_var} = _ag_reader.read_uint32();")
            lines.append(f'{indent}    if ({m_var} != 0x1cb5c415U) throw std::runtime_error("Expected boxed Vector constructor 0x1cb5c415");')
        lines.append(f"{indent}    const int32_t {c_var} = _ag_reader.read_int32();")
        lines.append(f'{indent}    if ({c_var} < 0 || {c_var} > 1000000) throw std::runtime_error("TL vector count out of bounds");')
        lines.append(f"{indent}    {cpp_vec} {t_var};")
        lines.append(f"{indent}    {t_var}.reserve(static_cast<size_t>({c_var}));")
        lines.append(f"{indent}    for (int32_t {i_var} = 0; {i_var} < {c_var}; ++{i_var}) {{")
        if inner.lower().startswith("vector<"):
            lines.append(f"{indent}        {map_tl_type_to_cpp(inner, base_iface)} {e_var};")
            emit_read_assign(lines, indent + "        ", e_var, inner, base_iface, depth + 1)
            lines.append(f"{indent}        {t_var}.push_back(std::move({e_var}));")
        elif is_bare_concrete_type(inner):
            lines.append(f"{indent}        {sanitize_ident(inner)} {e_var};")
            lines.append(f"{indent}        {e_var}.deserialize_body(_ag_reader);")
            lines.append(f"{indent}        {t_var}.push_back(std::move({e_var}));")
        else:
            lines.append(f"{indent}        {t_var}.push_back({emit_read_expr(inner, base_iface)});")
        lines.append(f"{indent}    }}")
        lines.append(f"{indent}    {target_expr} = std::move({t_var});")
        lines.append(f"{indent}}}")
    elif is_bare_concrete_type(tl_type):
        t_var = f"_ag_bare_{depth}"
        lines.append(f"{indent}{{")
        lines.append(f"{indent}    {sanitize_ident(tl_type)} {t_var};")
        lines.append(f"{indent}    {t_var}.deserialize_body(_ag_reader);")
        lines.append(f"{indent}    {target_expr} = std::move({t_var});")
        lines.append(f"{indent}}}")
    else:
        lines.append(f"{indent}{target_expr} = {emit_read_expr(tl_type, base_iface)};")


def collect_interfaces(entries, base_iface: str):
    interfaces = {"int128", "int256"}
    for entry in entries:
        ret = entry["returns"]
        if ret != "X":
            interfaces.add(sanitize_ident(ret))
        for arg in parse_args(entry["args"], base_iface):
            tl_t = arg["tl_type"]
            while tl_t.lower().startswith("vector<"):
                tl_t = tl_t[7:-1].strip()
            if tl_t not in ("#", "int", "long", "double", "string", "bytes", "Bool", "true", "int128", "int256", "!X"):
                if not is_bare_concrete_type(tl_t):
                    interfaces.add(sanitize_ident(tl_t))
    return sorted(interfaces)


def generate_method_impls(entry, cpp_namespace: str, base_iface: str):
    name = sanitize_ident(entry["name"])
    qual_name = f"::{cpp_namespace}::{name}"
    args = parse_args(entry["args"], base_iface)
    has_id = bool(entry["id"])

    flag_groups = defaultdict(list)
    known_masks = defaultdict(int)
    for arg in args:
        if arg["is_conditional"]:
            flag_groups[(arg["flag_var"], arg["flag_index"])].append(arg)
            known_masks[arg["flag_var"]] |= (1 << arg["flag_index"])

    lines = []

    lines.append(f"void {name}::serialize(mtproto::BinaryWriter& _ag_writer) const {{")
    if has_id:
        lines.append("    _ag_writer.write_uint32(ID);")
    lines.append("    serialize_body(_ag_writer);")
    lines.append("}\n")

    lines.append(f"void {name}::serialize_body(mtproto::BinaryWriter& _ag_writer) const {{")
    if not args:
        lines.append("    (void)_ag_writer;")
    else:
        flag_fields = [a["name"] for a in args if a["is_flag"]]
        for fvar in flag_fields:
            mask = known_masks[fvar] & 0xFFFFFFFF
            lines.append(f"    uint32_t _ag_eff_{fvar} = (this->{fvar} & ~0x{mask:08x}U);")
            for (gv, bit), group in sorted(flag_groups.items()):
                if gv != fvar:
                    continue
                conds = []
                for ga in group:
                    if ga["tl_type"] == "true":
                        conds.append(f"this->{ga['name']}")
                    else:
                        conds.append(f"this->{ga['name']}.has_value()")
                cond_expr = " || ".join(conds)
                lines.append(f"    if ({cond_expr}) _ag_eff_{fvar} |= (1U << {bit});")

        for arg in args:
            mem = f"this->{arg['name']}"
            if arg["is_flag"]:
                lines.append(f"    _ag_writer.write_uint32(_ag_eff_{arg['name']});")
            elif arg["is_conditional"]:
                if arg["tl_type"] == "true":
                    continue
                group = flag_groups[(arg["flag_var"], arg["flag_index"])]
                if len(group) == 1:
                    lines.append(f"    if ({mem}.has_value()) {{")
                    emit_write_expr(lines, "        ", f"*{mem}", arg["tl_type"], name, arg["name"], base_iface)
                    lines.append("    }")
                else:
                    lines.append(f"    if (_ag_eff_{arg['flag_var']} & (1U << {arg['flag_index']})) {{")
                    lines.append(f"        if ({mem}.has_value()) {{")
                    emit_write_expr(lines, "            ", f"*{mem}", arg["tl_type"], name, arg["name"], base_iface)
                    lines.append("        } else {")
                    dval = default_value_for_tl(arg["tl_type"], base_iface)
                    if dval is not None:
                        emit_write_expr(lines, "            ", dval, arg["tl_type"], name, arg["name"], base_iface)
                    else:
                        lines.append(f'            throw std::invalid_argument("{name}::{arg["name"]} must be set when shared flag bit is active");')
                    lines.append("        }")
                    lines.append("    }")
            else:
                emit_write_expr(lines, "    ", mem, arg["tl_type"], name, arg["name"], base_iface)
    lines.append("}\n")

    lines.append(f"void {name}::deserialize_body(mtproto::BinaryReader& _ag_reader) {{")
    if not args:
        lines.append("    (void)_ag_reader;")
    else:
        for arg in args:
            mem = f"this->{arg['name']}"
            fvar_mem = f"this->{arg['flag_var']}"
            if arg["is_flag"]:
                lines.append(f"    {mem} = _ag_reader.read_uint32();")
            elif arg["is_conditional"]:
                if arg["tl_type"] == "true":
                    lines.append(f"    {mem} = ({fvar_mem} & (1U << {arg['flag_index']})) != 0;")
                else:
                    lines.append(f"    if ({fvar_mem} & (1U << {arg['flag_index']})) {{")
                    emit_read_assign(lines, "        ", mem, arg["tl_type"], base_iface)
                    lines.append("    } else {")
                    lines.append(f"        {mem}.reset();")
                    lines.append("    }")
            else:
                emit_read_assign(lines, "    ", mem, arg["tl_type"], base_iface)
    lines.append("}\n")

    lines.append(f"std::shared_ptr<{qual_name}> {name}::deserialize(mtproto::BinaryReader& _ag_reader) {{")
    lines.append("    const uint32_t _ag_ctor = _ag_reader.read_uint32();")
    lines.append("    if (_ag_ctor != ID) {")
    lines.append("        std::ostringstream _ag_ss;")
    lines.append(f'        _ag_ss << "Expected {name} constructor 0x" << std::hex << ID << " but got 0x" << _ag_ctor;')
    lines.append("        throw std::runtime_error(_ag_ss.str());")
    lines.append("    }")
    lines.append(f"    auto _ag_obj = std::make_shared<{qual_name}>();")
    lines.append("    _ag_obj->deserialize_body(_ag_reader);")
    lines.append("    return _ag_obj;")
    lines.append("}\n")

    return "\n".join(lines)


def generate_schema_bundle(
    tl_entries,
    cpp_namespace: str,
    base_iface: str,
    header_path: str,
    header_include: str,
    cpp_shard_paths,
    factory_cpp_path: str,
    extra_footer: str = "",
):
    filtered = []
    seen_names = set()
    for e in tl_entries:
        cpp_name = sanitize_ident(e["name"])
        if cpp_name in SKIP_BUILTINS or cpp_name in seen_names:
            continue
        seen_names.add(cpp_name)
        filtered.append(e)

    interfaces = collect_interfaces(filtered, base_iface)

    os.makedirs(os.path.dirname(header_path), exist_ok=True)
    with open(header_path, "w", encoding="utf-8") as hf:
        hf.write("#pragma once\n\n")
        hf.write("// Auto-generated by codegen/generator.py. Do not edit manually.\n")
        hf.write("#include <array>\n")
        hf.write("#include <cstdint>\n")
        hf.write("#include <memory>\n")
        hf.write("#include <optional>\n")
        hf.write("#include <sstream>\n")
        hf.write("#include <stdexcept>\n")
        hf.write("#include <string>\n")
        hf.write("#include <vector>\n")
        hf.write('#include "auragram/mtproto/binary_reader.hpp"\n')
        hf.write('#include "auragram/mtproto/binary_writer.hpp"\n\n')
        hf.write(f"namespace {cpp_namespace} {{\n\n")

        hf.write(f"struct {base_iface} {{\n")
        hf.write(f"    virtual ~{base_iface}() = default;\n")
        hf.write("    virtual uint32_t constructor_id() const { return 0; }\n")
        hf.write("    virtual void serialize(mtproto::BinaryWriter& writer) const = 0;\n")
        hf.write('    virtual void deserialize_body(mtproto::BinaryReader& /*reader*/) { throw std::runtime_error("deserialize_body not implemented for custom TL object"); }\n')
        hf.write(f"    static std::shared_ptr<{base_iface}> deserialize(mtproto::BinaryReader& reader);\n")
        hf.write("};\n\n")

        hf.write(f"std::shared_ptr<{base_iface}> create_tl_object(uint32_t constructor_id);\n\n")
        hf.write("template <typename T>\n")
        hf.write("inline std::shared_ptr<T> deserialize_as(mtproto::BinaryReader& reader) {\n")
        hf.write(f"    auto obj = {base_iface}::deserialize(reader);\n")
        hf.write("    auto typed = std::dynamic_pointer_cast<T>(obj);\n")
        hf.write("    if (!typed) {\n")
        hf.write("        std::ostringstream ss;\n")
        hf.write('        ss << "TL type mismatch for constructor 0x" << std::hex << (obj ? obj->constructor_id() : 0);\n')
        hf.write("        throw std::runtime_error(ss.str());\n")
        hf.write("    }\n")
        hf.write("    return typed;\n")
        hf.write("}\n\n")

        for iface in interfaces:
            hf.write(f"struct I{iface} : public {base_iface} {{\n")
            hf.write(f"    virtual ~I{iface}() = default;\n")
            hf.write("};\n\n")

        for entry in filtered:
            hf.write(f"struct {sanitize_ident(entry['name'])};\n")
        hf.write("\n")

        for entry in filtered:
            name = sanitize_ident(entry["name"])
            iface_name = sanitize_ident(entry["returns"])
            base = base_iface if entry["returns"] == "X" else f"I{iface_name}"
            t_id = entry["id"].replace("#", "0x") if entry["id"] else "0x00000000"
            t_id_u = f"{t_id}U"
            args = parse_args(entry["args"], base_iface)

            hf.write(f"// {entry['raw']}\n")
            hf.write(f"struct {name} : public {base} {{\n")
            hf.write(f"    static constexpr uint32_t ID = {t_id_u};\n\n")
            for arg in args:
                init = default_initializer(arg["cpp_type"])
                hf.write(f"    {arg['cpp_type']} {arg['name']}{init};\n")
            hf.write("\n    uint32_t constructor_id() const override { return ID; }\n")
            hf.write("    void serialize(mtproto::BinaryWriter& writer) const override;\n")
            hf.write("    void serialize_body(mtproto::BinaryWriter& writer) const;\n")
            hf.write("    void deserialize_body(mtproto::BinaryReader& reader) override;\n")
            hf.write(f"    static std::shared_ptr<::{cpp_namespace}::{name}> deserialize(mtproto::BinaryReader& reader);\n")
            hf.write("};\n\n")

        if extra_footer:
            hf.write(extra_footer)
        hf.write(f"}} // namespace {cpp_namespace}\n")

    num_shards = len(cpp_shard_paths)
    shard_handles = []
    for sp in cpp_shard_paths:
        os.makedirs(os.path.dirname(sp), exist_ok=True)
        sh = open(sp, "w", encoding="utf-8")
        sh.write(f'#include "{header_include}"\n\n')
        sh.write("#include <sstream>\n")
        sh.write("#include <stdexcept>\n\n")
        sh.write(f"namespace {cpp_namespace} {{\n\n")
        shard_handles.append(sh)

    for idx, entry in enumerate(filtered):
        shard_handles[idx % num_shards].write(generate_method_impls(entry, cpp_namespace, base_iface))
        shard_handles[idx % num_shards].write("\n")

    for sh in shard_handles:
        sh.write(f"}} // namespace {cpp_namespace}\n")
        sh.close()

    factory_map = {}
    for entry in filtered:
        t_id = entry["id"]
        if not t_id:
            continue
        if entry["name"].endswith("Prefix") and entry["returns"] == "Error" and entry["is_function"]:
            continue
        factory_map[t_id.replace("#", "0x").lower()] = f"::{cpp_namespace}::{sanitize_ident(entry['name'])}"

    os.makedirs(os.path.dirname(factory_cpp_path), exist_ok=True)
    with open(factory_cpp_path, "w", encoding="utf-8") as ff:
        ff.write(f'#include "{header_include}"\n\n')
        ff.write("#include <sstream>\n")
        ff.write("#include <stdexcept>\n\n")
        ff.write(f"namespace {cpp_namespace} {{\n\n")
        ff.write(f"std::shared_ptr<{base_iface}> create_tl_object(uint32_t constructor_id) {{\n")
        ff.write("    switch (constructor_id) {\n")
        for hex_id, qual_name in factory_map.items():
            ff.write(f"        case {hex_id}U: return std::make_shared<{qual_name}>();\n")
        ff.write("        default: return nullptr;\n")
        ff.write("    }\n")
        ff.write("}\n\n")
        ff.write(f"std::shared_ptr<{base_iface}> {base_iface}::deserialize(mtproto::BinaryReader& reader) {{\n")
        ff.write("    struct DepthGuard {\n")
        ff.write("        int& depth;\n")
        ff.write("        explicit DepthGuard(int& d) : depth(d) {\n")
        ff.write("            if (++depth > 1024) {\n")
        ff.write("                --depth;\n")
        ff.write('                throw std::runtime_error("TL deserialization exceeded maximum nesting depth");\n')
        ff.write("            }\n")
        ff.write("        }\n")
        ff.write("        ~DepthGuard() { --depth; }\n")
        ff.write("    };\n")
        ff.write("    thread_local int tl_decode_depth = 0;\n")
        ff.write("    DepthGuard guard(tl_decode_depth);\n")
        ff.write("    const uint32_t ctor = reader.read_uint32();\n")
        ff.write("    auto obj = create_tl_object(ctor);\n")
        ff.write("    if (!obj) {\n")
        ff.write("        std::ostringstream ss;\n")
        ff.write('        ss << "Unknown TL constructor ID: 0x" << std::hex << ctor;\n')
        ff.write("        throw std::runtime_error(ss.str());\n")
        ff.write("    }\n")
        ff.write("    obj->deserialize_body(reader);\n")
        ff.write("    return obj;\n")
        ff.write("}\n\n")
        ff.write(f"}} // namespace {cpp_namespace}\n")


def generate_client_api_header(api_types, api_funcs, out_path: str):
    known_interfaces = set()
    for t in api_types:
        rt = t["returns"]
        if rt not in SKIP_BUILTINS and not rt.lower().startswith("vector<"):
            known_interfaces.add(rt)

    ns_groups = defaultdict(list)
    for fn in api_funcs:
        fn_name = fn["name"]
        if "." in fn_name:
            ns, method = fn_name.split(".", 1)
        else:
            ns, method = "root", fn_name
        ns_groups[ns].append((method, fn))

    def emit_method(f, method_name: str, fn):
        req_struct = sanitize_ident(fn["name"])
        m_ident = sanitize_ident(method_name)
        rt = fn["returns"].strip()

        if rt == "Bool":
            f.write(f"    ::boost::asio::awaitable<bool> {m_ident}(const ::auragram::api::{req_struct}& req) const {{\n")
            f.write("        ::auragram::mtproto::BinaryWriter w;\n")
            f.write("        req.serialize(w);\n")
            f.write("        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));\n")
            f.write("        ::auragram::mtproto::BinaryReader r(resp);\n")
            f.write("        co_return r.read_bool();\n")
            f.write("    }\n")
        elif rt == "int":
            f.write(f"    ::boost::asio::awaitable<int32_t> {m_ident}(const ::auragram::api::{req_struct}& req) const {{\n")
            f.write("        ::auragram::mtproto::BinaryWriter w;\n")
            f.write("        req.serialize(w);\n")
            f.write("        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));\n")
            f.write("        ::auragram::mtproto::BinaryReader r(resp);\n")
            f.write("        co_return r.read_int32();\n")
            f.write("    }\n")
        elif rt == "long":
            f.write(f"    ::boost::asio::awaitable<int64_t> {m_ident}(const ::auragram::api::{req_struct}& req) const {{\n")
            f.write("        ::auragram::mtproto::BinaryWriter w;\n")
            f.write("        req.serialize(w);\n")
            f.write("        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));\n")
            f.write("        ::auragram::mtproto::BinaryReader r(resp);\n")
            f.write("        co_return r.read_int64();\n")
            f.write("    }\n")
        elif rt == "string":
            f.write(f"    ::boost::asio::awaitable<std::string> {m_ident}(const ::auragram::api::{req_struct}& req) const {{\n")
            f.write("        ::auragram::mtproto::BinaryWriter w;\n")
            f.write("        req.serialize(w);\n")
            f.write("        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));\n")
            f.write("        ::auragram::mtproto::BinaryReader r(resp);\n")
            f.write("        co_return r.read_string();\n")
            f.write("    }\n")
        elif rt.lower().startswith("vector<"):
            inner = rt[7:-1].strip()
            if inner in known_interfaces:
                iface = "I" + sanitize_ident(inner)
                f.write(f"    ::boost::asio::awaitable<std::vector<std::shared_ptr<::auragram::api::{iface}>>> {m_ident}(const ::auragram::api::{req_struct}& req) const {{\n")
                f.write("        ::auragram::mtproto::BinaryWriter w;\n")
                f.write("        req.serialize(w);\n")
                f.write("        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));\n")
                f.write("        ::auragram::mtproto::BinaryReader r(resp);\n")
                f.write("        if (r.read_uint32() != 0x1cb5c415U) {\n")
                f.write('            throw std::runtime_error("Expected TL Vector in response");\n')
                f.write("        }\n")
                f.write("        const int32_t cnt = r.read_int32();\n")
                f.write("        if (cnt < 0 || cnt > 100000) {\n")
                f.write('            throw std::runtime_error("TL Vector count out of bounds");\n')
                f.write("        }\n")
                f.write(f"        std::vector<std::shared_ptr<::auragram::api::{iface}>> out;\n")
                f.write("        out.reserve(static_cast<size_t>(cnt));\n")
                f.write("        for (int32_t i = 0; i < cnt; ++i) {\n")
                f.write("            auto obj = ::auragram::api::ITLObject::deserialize(r);\n")
                f.write("            client_.cache_entities_from_object(obj);\n")
                f.write(f"            auto typed = std::dynamic_pointer_cast<::auragram::api::{iface}>(obj);\n")
                f.write("            if (!typed) throw std::runtime_error(\"TL Vector element type mismatch\");\n")
                f.write("            out.push_back(std::move(typed));\n")
                f.write("        }\n")
                f.write("        co_return out;\n")
                f.write("    }\n")
            elif inner in ("int", "long", "string"):
                cpp_el = {"int": "int32_t", "long": "int64_t", "string": "std::string"}[inner]
                read_fn = {"int": "read_int32()", "long": "read_int64()", "string": "read_string()"}[inner]
                f.write(f"    ::boost::asio::awaitable<std::vector<{cpp_el}>> {m_ident}(const ::auragram::api::{req_struct}& req) const {{\n")
                f.write("        ::auragram::mtproto::BinaryWriter w;\n")
                f.write("        req.serialize(w);\n")
                f.write("        auto resp = co_await client_.invoke(client_.wrap_query(w.release_buffer()));\n")
                f.write("        ::auragram::mtproto::BinaryReader r(resp);\n")
                f.write("        if (r.read_uint32() != 0x1cb5c415U) throw std::runtime_error(\"Expected TL Vector\");\n")
                f.write("        const int32_t cnt = r.read_int32();\n")
                f.write("        if (cnt < 0 || cnt > 100000) throw std::runtime_error(\"TL Vector count out of bounds\");\n")
                f.write(f"        std::vector<{cpp_el}> out;\n")
                f.write("        out.reserve(static_cast<size_t>(cnt));\n")
                f.write(f"        for (int32_t i = 0; i < cnt; ++i) out.push_back(r.{read_fn});\n")
                f.write("        co_return out;\n")
                f.write("    }\n")
            else:
                f.write(f"    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::ITLObject>> {m_ident}(const ::auragram::api::{req_struct}& req) const {{\n")
                f.write("        co_return co_await client_.invoke_generic(req);\n")
                f.write("    }\n")
        elif rt in known_interfaces:
            iface = "I" + sanitize_ident(rt)
            f.write(f"    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::{iface}>> {m_ident}(const ::auragram::api::{req_struct}& req) const {{\n")
            f.write(f"        co_return co_await client_.invoke_tl<::auragram::api::{iface}>(req);\n")
            f.write("    }\n")
        else:
            f.write(f"    ::boost::asio::awaitable<std::shared_ptr<::auragram::api::ITLObject>> {m_ident}(const ::auragram::api::{req_struct}& req) const {{\n")
            f.write("        co_return co_await client_.invoke_generic(req);\n")
            f.write("    }\n")

    with open(out_path, "w", encoding="utf-8") as f:
        f.write("#pragma once\n\n")
        f.write("// Auto-generated typed Telegram Layer 229 RPC facades\n")
        f.write("#include <cstdint>\n#include <memory>\n#include <stdexcept>\n#include <string>\n#include <vector>\n\n")
        f.write("namespace auragram::api {\n\n")

        for ns in sorted(ns_groups.keys()):
            if ns == "root":
                continue
            cls = sanitize_ident(ns) + "_api"
            f.write(f"class {cls} {{\npublic:\n")
            f.write(f"    explicit {cls}(::auragram::TelegramClient& client) : client_(client) {{}}\n")
            for method_name, fn in ns_groups[ns]:
                emit_method(f, method_name, fn)
            f.write("private:\n    ::auragram::TelegramClient& client_;\n};\n\n")

        f.write("class ClientApi {\npublic:\n")
        f.write("    explicit ClientApi(::auragram::TelegramClient& client) : client_(client) {}\n")
        for ns in sorted(ns_groups.keys()):
            if ns == "root":
                continue
            cls = sanitize_ident(ns) + "_api"
            acc = sanitize_ident(ns)
            f.write(f"    {cls} {acc}() const {{ return {cls}(client_); }}\n")
        for method_name, fn in ns_groups.get("root", []):
            emit_method(f, method_name, fn)
        f.write("private:\n    ::auragram::TelegramClient& client_;\n};\n\n")
        f.write("} // namespace auragram::api\n")


def main():
    codegen_dir = os.path.dirname(os.path.abspath(__file__))
    root_dir = os.path.dirname(codegen_dir)
    schema_dir = os.path.join(codegen_dir, "schema")

    api_types, api_funcs = parse_tl(os.path.join(schema_dir, "api.tl"))
    mt_types, mt_funcs = parse_tl(os.path.join(schema_dir, "mtproto.tl"))

    extra_api_aliases = (
        "using ReplyInlineMarkup = replyInlineMarkup;\n"
        "using KeyboardButtonCallback = inlineButtonTypeCallback;\n\n"
    )

    generate_schema_bundle(
        tl_entries=api_types + api_funcs,
        cpp_namespace="auragram::api",
        base_iface="ITLObject",
        header_path=os.path.join(root_dir, "include/auragram/api/types.hpp"),
        header_include="auragram/api/types.hpp",
        cpp_shard_paths=[os.path.join(root_dir, f"src/api_types_{i}.cpp") for i in range(4)],
        factory_cpp_path=os.path.join(root_dir, "src/api_factory.cpp"),
        extra_footer=extra_api_aliases,
    )

    generate_schema_bundle(
        tl_entries=mt_types + mt_funcs,
        cpp_namespace="auragram::mtproto::tl",
        base_iface="IMTProtoObject",
        header_path=os.path.join(root_dir, "include/auragram/mtproto/mtproto_types.hpp"),
        header_include="auragram/mtproto/mtproto_types.hpp",
        cpp_shard_paths=[os.path.join(root_dir, "src/mtproto_types.cpp")],
        factory_cpp_path=os.path.join(root_dir, "src/mtproto_factory.cpp"),
    )

    generate_client_api_header(
        api_types=api_types,
        api_funcs=api_funcs,
        out_path=os.path.join(root_dir, "include/auragram/api/methods.hpp"),
    )

    print("Generated API, MTProto TL types, and typed ClientApi facades cleanly!")


if __name__ == "__main__":
    main()
