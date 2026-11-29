# Decodes the JS-encoded requests with the official protobuf library and prints them.
import sys
sys.path.insert(0, sys.argv[1])
import flipper_pb2
from google.protobuf.internal.decoder import _DecodeVarint32
data = bytes.fromhex(open(sys.argv[2]).read().strip())
pos = 0
while pos < len(data):
    n, pos = _DecodeVarint32(data, pos)
    m = flipper_pb2.Main()
    m.ParseFromString(data[pos:pos + n])
    pos += n
    content = m.WhichOneof("content")
    detail = getattr(m, content)
    extra = ""
    if content == "storage_write_request":
        extra = f" path={detail.path} has_file={detail.HasField('file')} data_len={len(detail.file.data)}"
    else:
        extra = " " + str(detail).replace("\n", " ").strip()
    print(f"id={m.command_id} has_next={m.has_next} {content}{extra}")
