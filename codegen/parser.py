import os
import re
import urllib.request

API_TL_URL = "https://raw.githubusercontent.com/telegramdesktop/tdesktop/dev/Telegram/SourceFiles/mtproto/scheme/api.tl"
MTPROTO_TL_URL = "https://raw.githubusercontent.com/tdlib/td/master/td/generate/scheme/mtproto_api.tl"

TL_REGEX = re.compile(
    r"^(?P<name>[a-zA-Z0-9_.]+)(?P<id>#[0-9a-fA-F]+)?\s*(?P<args>.*?)\s*=\s*(?P<type>[a-zA-Z0-9_.<>\s]+);$"
)


def download_file(url, path):
    print(f"Downloading {url}...")
    urllib.request.urlretrieve(url, path)
    print(f"Saved to {path}")


def parse_tl(filepath):
    types = []
    functions = []
    is_functions_section = False

    with open(filepath, "r", encoding="utf-8") as f:
        for raw_line in f:
            line = raw_line.strip()
            if not line or line.startswith("//"):
                continue
            if line == "---functions---":
                is_functions_section = True
                continue
            if line == "---types---":
                is_functions_section = False
                continue

            match = TL_REGEX.match(line)
            if not match:
                continue

            entry = {
                "name": match.group("name"),
                "id": match.group("id"),
                "args": match.group("args").strip(),
                "returns": match.group("type").strip(),
                "is_function": is_functions_section,
                "raw": line,
            }

            if is_functions_section:
                functions.append(entry)
            else:
                types.append(entry)

    return types, functions


def main():
    schema_dir = os.path.join(os.path.dirname(__file__), "schema")
    os.makedirs(schema_dir, exist_ok=True)
    api_path = os.path.join(schema_dir, "api.tl")
    mtproto_path = os.path.join(schema_dir, "mtproto.tl")

    api_types, api_funcs = parse_tl(api_path)
    mt_types, mt_funcs = parse_tl(mtproto_path)
    print(f"API: {len(api_types)} types, {len(api_funcs)} functions")
    print(f"MTProto: {len(mt_types)} types, {len(mt_funcs)} functions")


if __name__ == "__main__":
    main()
