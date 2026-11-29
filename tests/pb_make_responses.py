# Builds Flipper-style responses with the official protobuf library, for the JS decoder test.
import json, sys
sys.path.insert(0, sys.argv[1])
import flipper_pb2, storage_pb2, system_pb2
from google.protobuf.internal.encoder import _VarintBytes

def delim(m):
    b = m.SerializeToString()
    return _VarintBytes(len(b)) + b

out = b""
# Device info: two key/value replies, has_next on the first
for i, (k, v) in enumerate([("hardware_name", "Testy"), ("firmware_version", "xtrm-001")]):
    m = flipper_pb2.Main(command_id=7, has_next=(i == 0))
    m.system_device_info_response.key = k
    m.system_device_info_response.value = v
    out += delim(m)
# Storage info with a value above 2^32
m = flipper_pb2.Main(command_id=8)
m.storage_info_response.total_space = 63_999_999_999
m.storage_info_response.free_space = 5_000_000_123
out += delim(m)
# Write OK (empty), and a write error
m = flipper_pb2.Main(command_id=9); m.empty.SetInParent(); out += delim(m)
m = flipper_pb2.Main(command_id=10, command_status=flipper_pb2.ERROR_STORAGE_INTERNAL); m.empty.SetInParent(); out += delim(m)
# MD5 and update responses
m = flipper_pb2.Main(command_id=11); m.storage_md5sum_response.md5sum = "d41d8cd98f00b204e9800998ecf8427e"; out += delim(m)
m = flipper_pb2.Main(command_id=12); m.system_update_response.code = 0; out += delim(m)
m = flipper_pb2.Main(command_id=13, command_status=flipper_pb2.ERROR_INVALID_PARAMETERS); m.system_update_response.code = 8; out += delim(m)
m = flipper_pb2.Main(command_id=14); m.system_ping_response.data = bytes([1, 2, 3]); out += delim(m)
print(out.hex())
