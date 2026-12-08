# Sets the PE checksum and driver flags on the built .sys
import sys, pefile
p = pefile.PE(sys.argv[1])
p.OPTIONAL_HEADER.DllCharacteristics = 0
p.FILE_HEADER.Characteristics &= ~0x2000  # drop IMAGE_FILE_DLL, drivers aren't DLLs
p.OPTIONAL_HEADER.CheckSum = p.generate_checksum()
p.write(sys.argv[1] + ".tmp")
p.close()
import os; os.replace(sys.argv[1] + ".tmp", sys.argv[1])
p = pefile.PE(sys.argv[1])
print("machine", hex(p.FILE_HEADER.Machine), "subsys", p.OPTIONAL_HEADER.Subsystem,
      "ver", p.OPTIONAL_HEADER.MajorSubsystemVersion, p.OPTIONAL_HEADER.MinorSubsystemVersion,
      "checksum ok", p.verify_checksum(), "relocs", hasattr(p, "DIRECTORY_ENTRY_BASERELOC"))
for e in p.DIRECTORY_ENTRY_IMPORT:
    print(e.dll.decode(), [i.name.decode() for i in e.imports])
