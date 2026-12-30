"""Check the payloads and UIDs of the Series 80 developer package."""
import binascii
from pathlib import Path
from struct import unpack_from
import zlib

def check(data, ids):
    assert unpack_from("<3I", data)==ids
    for i in range(2):
        assert binascii.crc_hqx(data[i:12:2],0)==unpack_from("<H",data,12+i*2)[0]

uid=0x0e4e5054
sis=Path("Navit.sis").read_bytes()
check(sis,(uid,0x10003a12,0x10000419))
assert binascii.crc_hqx(sis[:16]+sis[18:],0)==unpack_from("<H",sis,16)[0]
assert unpack_from("<HH",sis,18)==(1,3)
start=unpack_from("<I",sis,52)[0]
for i,name in enumerate(("Navit.aif","Navit.rsc","Navit.app")):
    record=unpack_from("<12I",sis,start+i*48)
    length,at,size,offset,original=record[5:10]
    assert sis[at:at+length].decode("utf-16le")=="!:\\system\\apps\\Navit\\"+name
    content=zlib.decompress(sis[offset:offset+size])
    assert content==Path(name).read_bytes() and len(content)==original
    print(name,len(content))
    if name=="Navit.aif": check(content,(0x101fb032,0,uid))
check(content,(0x10000079,0x100039ce,uid))
assert content[16:20]==b"EPOC"
assert unpack_from("<I",content,92)[0]==1
assert unpack_from("<I",content,52)[0]==0
print("SIS checksum, UIDs, files and E32 export passed")
