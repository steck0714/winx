// SPDX-License-Identifier: BSD-2-Clause-Patent
#include <Uefi.h>

#include <Guid/FileInfo.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DevicePathLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PrintLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiBootManagerLib.h>
#include <Protocol/SimpleFileSystem.h>

#include "SwitchBootEntries.h"

BOOLEAN  gWinxStorageWaited = FALSE;

#define WINX_ENTRY_MANIFEST       L"\\bootloader\\res\\winx\\entries.ini"
#define WINX_ENTRY_MAX_COUNT      64
#define WINX_ENTRY_MAX_FILE_SIZE  (64U * 1024U)
#define WINX_ENTRY_LINE_CHARS     512

STATIC
CHAR16
AsciiLower (
  IN CHAR16  Character
  )
{
  if ((Character >= L'A') && (Character <= L'Z')) {
    return (CHAR16)(Character + (L'a' - L'A'));
  }

  return Character;
}

STATIC
BOOLEAN
AsciiEqualsNoCase (
  IN CONST CHAR16  *Left,
  IN CONST CHAR16  *Right
  )
{
  if ((Left == NULL) || (Right == NULL)) {
    return FALSE;
  }

  while ((*Left != L'\0') && (*Right != L'\0')) {
    if (AsciiLower (*Left) != AsciiLower (*Right)) {
      return FALSE;
    }

    ++Left;
    ++Right;
  }

  return (BOOLEAN)(*Left == *Right);
}

STATIC
VOID
TrimField (
  IN OUT CHAR16  *Field
  )
{
  UINTN  Length;
  UINTN  Start;

  if (Field == NULL) {
    return;
  }

  Length = StrLen (Field);
  while ((Length > 0) && ((Field[Length - 1] == L' ') || (Field[Length - 1] == L'\t'))) {
    Field[--Length] = L'\0';
  }

  Start = 0;
  while ((Field[Start] == L' ') || (Field[Start] == L'\t')) {
    ++Start;
  }

  if (Start != 0) {
    CopyMem (Field, Field + Start, (Length - Start + 1) * sizeof (*Field));
  }
}

STATIC
BOOLEAN
IsEfiPath (
  IN CONST CHAR16  *Path
  )
{
  UINTN  Length;
  UINTN  Index;
  UINTN  ComponentStart;
  UINTN  ComponentLength;

  if ((Path == NULL) || (Path[0] != L'\\')) {
    return FALSE;
  }

  Length = StrLen (Path);
  if ((Length < 5) || (Length >= 260)) {
    return FALSE;
  }

  ComponentStart = 1;
  for (Index = 1; Index <= Length; ++Index) {
    if ((Path[Index] == L'/') || (Path[Index] == L':') || (Path[Index] == L'|')) {
      return FALSE;
    }

    if ((Path[Index] == L'\\') || (Path[Index] == L'\0')) {
      ComponentLength = Index - ComponentStart;
      if ((ComponentLength == 0) ||
          ((ComponentLength == 1) && (Path[ComponentStart] == L'.')) ||
          ((ComponentLength == 2) && (Path[ComponentStart] == L'.') && (Path[ComponentStart + 1] == L'.')))
      {
        return FALSE;
      }
      ComponentStart = Index + 1;
    }
  }

  return AsciiEqualsNoCase ((CONST CHAR16 *)(Path + Length - 4), L".efi");
}

STATIC
BOOLEAN
ParseCategory (
  IN  CONST CHAR16       *Name,
  OUT WINX_BOOT_CATEGORY *Category
  )
{
  if (Category == NULL) {
    return FALSE;
  }

  if (AsciiEqualsNoCase (Name, L"windows")) {
    *Category = WinxBootCategoryWindows;
    return TRUE;
  }

  if (AsciiEqualsNoCase (Name, L"linux")) {
    *Category = WinxBootCategoryLinux;
    return TRUE;
  }

  if (AsciiEqualsNoCase (Name, L"android")) {
    *Category = WinxBootCategoryAndroid;
    return TRUE;
  }

  if (AsciiEqualsNoCase (Name, L"other")) {
    *Category = WinxBootCategoryOther;
    return TRUE;
  }

  return FALSE;
}

STATIC
VOID
TryAddManifestLine (
  IN EFI_HANDLE                  Volume,
  IN EFI_FILE_PROTOCOL           *Root,
  IN OUT WINX_CUSTOM_BOOT_ENTRY  *Entries,
  IN OUT UINTN                   *EntryCount,
  IN OUT CHAR16                  *Line
  )
{
  CHAR16                    *Fields[3];
  UINTN                     FieldCount;
  UINTN                     Index;
  EFI_FILE_PROTOCOL         *Loader;
  EFI_FILE_INFO             *LoaderInfo;
  UINTN                     LoaderInfoSize;
  EFI_DEVICE_PATH_PROTOCOL  *DevicePath;
  WINX_BOOT_CATEGORY        Category;
  EFI_STATUS                Status;

  TrimField (Line);
  if ((Line[0] == L'\0') || (Line[0] == L'#') || (*EntryCount >= WINX_ENTRY_MAX_COUNT)) {
    return;
  }

  FieldCount = 1;
  Fields[0] = Line;
  for (Index = 0; (Line[Index] != L'\0') && (FieldCount < ARRAY_SIZE (Fields)); ++Index) {
    if (Line[Index] == L'|') {
      Line[Index] = L'\0';
      Fields[FieldCount++] = &Line[Index + 1];
    }
  }

  if (FieldCount != ARRAY_SIZE (Fields)) {
    return;
  }

  for (Index = 0; Index < ARRAY_SIZE (Fields); ++Index) {
    TrimField (Fields[Index]);
  }

  if ((Fields[0][0] == L'\0') || (Fields[1][0] == L'\0') ||
      !ParseCategory (Fields[1], &Category) || !IsEfiPath (Fields[2]))
  {
    return;
  }

  Loader = NULL;
  Status = Root->Open (Root, &Loader, Fields[2], EFI_FILE_MODE_READ, 0);
  if (EFI_ERROR (Status) || (Loader == NULL)) {
    return;
  }

  LoaderInfo = NULL;
  LoaderInfoSize = 0;
  Status = Loader->GetInfo (Loader, &gEfiFileInfoGuid, &LoaderInfoSize, NULL);
  if (Status == EFI_BUFFER_TOO_SMALL && LoaderInfoSize != 0) {
    LoaderInfo = AllocatePool (LoaderInfoSize);
    if (LoaderInfo != NULL) {
      Status = Loader->GetInfo (Loader, &gEfiFileInfoGuid, &LoaderInfoSize, LoaderInfo);
    }
  }
  if (EFI_ERROR (Status) || (LoaderInfo == NULL) ||
      ((LoaderInfo->Attribute & EFI_FILE_DIRECTORY) != 0))
  {
    if (LoaderInfo != NULL) {
      FreePool (LoaderInfo);
    }
    Loader->Close (Loader);
    return;
  }
  FreePool (LoaderInfo);
  Loader->Close (Loader);
  DevicePath = FileDevicePath (Volume, Fields[2]);
  if (DevicePath == NULL) {
    return;
  }

  Status = EfiBootManagerInitializeLoadOption (
             &Entries[*EntryCount].Option,
             LoadOptionNumberUnassigned,
             LoadOptionTypeBoot,
             LOAD_OPTION_ACTIVE,
             Fields[0],
             DevicePath,
             NULL,
             0
             );
  FreePool (DevicePath);
  if (EFI_ERROR (Status)) {
    EfiBootManagerFreeLoadOption (&Entries[*EntryCount].Option);
    return;
  }

  Entries[*EntryCount].Category = Category;
  ++*EntryCount;
}

STATIC
VOID
ReadManifestFromVolume (
  IN EFI_HANDLE                       Volume,
  IN EFI_SIMPLE_FILE_SYSTEM_PROTOCOL  *FileSystem,
  IN OUT WINX_CUSTOM_BOOT_ENTRY       *Entries,
  IN OUT UINTN                        *EntryCount
  )
{
  EFI_STATUS         Status;
  EFI_FILE_PROTOCOL  *Root;
  EFI_FILE_PROTOCOL  *Manifest;
  EFI_FILE_INFO      *Info;
  UINTN              InfoSize;
  UINTN              ReadSize;
  UINT8              *Buffer;
  UINTN              Offset;
  UINTN              LineLength;
  BOOLEAN            TooLong;
  CHAR16             Line[WINX_ENTRY_LINE_CHARS];

  Root = NULL;
  Manifest = NULL;
  Info = NULL;
  Buffer = NULL;
  Status = FileSystem->OpenVolume (FileSystem, &Root);
  if (EFI_ERROR (Status) || (Root == NULL)) {
    if (Root != NULL) {
      Root->Close (Root);
    }
    return;
  }

  Status = Root->Open (Root, &Manifest, WINX_ENTRY_MANIFEST, EFI_FILE_MODE_READ, 0);
  if (EFI_ERROR (Status) || (Manifest == NULL)) {
    goto Done;
  }

  InfoSize = 0;
  Status = Manifest->GetInfo (Manifest, &gEfiFileInfoGuid, &InfoSize, NULL);
  if ((Status != EFI_BUFFER_TOO_SMALL) || (InfoSize == 0)) {
    goto Done;
  }

  Info = AllocatePool (InfoSize);
  if (Info == NULL) {
    goto Done;
  }

  Status = Manifest->GetInfo (Manifest, &gEfiFileInfoGuid, &InfoSize, Info);
  if (EFI_ERROR (Status) || ((Info->Attribute & EFI_FILE_DIRECTORY) != 0) ||
      (Info->FileSize == 0) || (Info->FileSize > WINX_ENTRY_MAX_FILE_SIZE))
  {
    goto Done;
  }

  Buffer = AllocatePool ((UINTN)Info->FileSize);
  if (Buffer == NULL) {
    goto Done;
  }

  ReadSize = (UINTN)Info->FileSize;
  Status = Manifest->Read (Manifest, &ReadSize, Buffer);
  if (EFI_ERROR (Status) || (ReadSize != (UINTN)Info->FileSize)) {
    goto Done;
  }

  Offset = 0;
  // Accept an optional UTF-8 BOM, then parse the documented ASCII format.
  if ((ReadSize >= 3) && (Buffer[0] == 0xEF) && (Buffer[1] == 0xBB) && (Buffer[2] == 0xBF)) {
    Offset = 3;
  }

  LineLength = 0;
  TooLong = FALSE;
  for (; Offset <= ReadSize; ++Offset) {
    UINT8  Character;

    Character = (Offset == ReadSize) ? '\n' : Buffer[Offset];
    if ((Character == '\r') && (Offset < ReadSize)) {
      continue;
    }

    if (Character == '\n') {
      if (!TooLong) {
        Line[LineLength] = L'\0';
        TryAddManifestLine (Volume, Root, Entries, EntryCount, Line);
      }
      LineLength = 0;
      TooLong = FALSE;
      if (*EntryCount >= WINX_ENTRY_MAX_COUNT) {
        break;
      }
      continue;
    }

    if ((Character < 0x20) || (Character > 0x7E)) {
      TooLong = TRUE;
      continue;
    }

    if (LineLength + 1 < ARRAY_SIZE (Line)) {
      Line[LineLength++] = (CHAR16)Character;
    } else {
      TooLong = TRUE;
    }
  }

Done:
  if (Buffer != NULL) {
    FreePool (Buffer);
  }
  if (Info != NULL) {
    FreePool (Info);
  }
  if (Manifest != NULL) {
    Manifest->Close (Manifest);
  }
  Root->Close (Root);
}

// ---------------------------------------------------------------------------------------------
// Automatic OS detection. entries.ini is optional: every readable volume is probed for well-known
// loaders, so an installed Windows / Linux shows up without hand-written manifests. A loader counts
// only if it opens as a non-empty regular file (this rejects stale directory entries and 0-byte files).
// ---------------------------------------------------------------------------------------------
typedef struct {
  CONST CHAR16        *Name;
  WINX_BOOT_CATEGORY  Category;
  CONST CHAR16        *Path;
} WINX_AUTO_LOADER;

STATIC CONST WINX_AUTO_LOADER  mAutoLoaders[] = {
  { L"Windows Boot Manager", WinxBootCategoryWindows, L"\\EFI\\Microsoft\\Boot\\bootmgfw.efi" },
  { L"Windows (winx)",       WinxBootCategoryWindows, L"\\switchroot\\winx\\windows\\EFI\\BOOTAA64.EFI"                 },
  { L"Windows (winx, EFI\\BOOT)", WinxBootCategoryWindows, L"\\switchroot\\winx\\windows\\EFI\\BOOT\\BOOTAA64.EFI"           },
  { L"Windows (winx bootmgr)", WinxBootCategoryWindows, L"\\switchroot\\winx\\windows\\EFI\\Microsoft\\Boot\\bootmgfw.efi" },
  { L"Windows (removable)",  WinxBootCategoryWindows, L"\\EFI\\BOOT\\bootaa64.efi"             },
  { L"Ubuntu",               WinxBootCategoryLinux,   L"\\EFI\\ubuntu\\grubaa64.efi"           },
  { L"Fedora",               WinxBootCategoryLinux,   L"\\EFI\\fedora\\shimaa64.efi"           },
  { L"GRUB",                 WinxBootCategoryLinux,   L"\\EFI\\grub\\grubaa64.efi"             },
  { L"L4T Ubuntu (UEFI direct)", WinxBootCategoryLinux, L"\\EFI\\SwitchL4T\\grubaa64.efi"      },
  { L"L4T ini fix",          WinxBootCategoryLinux,   L"\\switchroot\\winx\\tools\\L4tIniFix.efi" },
  { L"Linux (L4T)",          WinxBootCategoryLinux,   L"\\EFI\\boot\\grubaa64.efi"             },
  { L"Android",              WinxBootCategoryAndroid, L"\\EFI\\android\\bootaa64.efi"          },
};

// Loaders that ARE WinPE, named by their own path. These never depend on what else the volume holds,
// so an installed Windows next to installer files is no longer mistaken for WinPE (and the other way
// round). EFI\\SwitchRescue is the frozen Rescue; LiteNV / LiteWR are the Lite WinPE paths.
STATIC CONST WINX_AUTO_LOADER  mWinPeLoaders[] = {
  { L"Rescue (WinPE)",       WinxBootCategoryOther,   L"\\EFI\\SwitchRescue\\bootmgfw.efi"        },
  { L"WinPE (Lite NV)",      WinxBootCategoryOther,   L"\\EFI\\LiteNV\\bootmgfw.efi"              },
  { L"WinPE (Lite WR)",      WinxBootCategoryOther,   L"\\EFI\\LiteWR\\bootmgfw.efi"              },
};

STATIC
BOOLEAN
LoaderIsRegularFile (
  IN EFI_FILE_PROTOCOL  *Root,
  IN CONST CHAR16       *Path
  )
{
  EFI_FILE_PROTOCOL  *File;
  EFI_FILE_INFO      *Info;
  UINTN              InfoSize;
  BOOLEAN            Ok;
  EFI_STATUS         Status;

  File = NULL;
  Status = Root->Open (Root, &File, (CHAR16 *)Path, EFI_FILE_MODE_READ, 0);
  if (EFI_ERROR (Status) || (File == NULL)) {
    return FALSE;
  }

  Ok = FALSE;
  Info = NULL;
  InfoSize = 0;
  Status = File->GetInfo (File, &gEfiFileInfoGuid, &InfoSize, NULL);
  if ((Status == EFI_BUFFER_TOO_SMALL) && (InfoSize != 0)) {
    Info = AllocatePool (InfoSize);
    if ((Info != NULL) && !EFI_ERROR (File->GetInfo (File, &gEfiFileInfoGuid, &InfoSize, Info))) {
      Ok = (BOOLEAN)(((Info->Attribute & EFI_FILE_DIRECTORY) == 0) && (Info->FileSize != 0));
    }
  }

  if (Info != NULL) {
    FreePool (Info);
  }

  File->Close (File);
  return Ok;
}

// True when the path opens at all (the WinPE marker file is intentionally empty).
STATIC
BOOLEAN
PathExists (
  IN EFI_FILE_PROTOCOL  *Root,
  IN CONST CHAR16       *Path
  )
{
  EFI_FILE_PROTOCOL  *File;

  File = NULL;
  if (EFI_ERROR (Root->Open (Root, &File, (CHAR16 *)Path, EFI_FILE_MODE_READ, 0)) || (File == NULL)) {
    return FALSE;
  }

  File->Close (File);
  return TRUE;
}

STATIC
BOOLEAN
HasEntryForPath (
  IN WINX_CUSTOM_BOOT_ENTRY      *Entries,
  IN UINTN                       Count,
  IN EFI_DEVICE_PATH_PROTOCOL    *Path
  )
{
  UINTN  Index;
  UINTN  Size;

  Size = GetDevicePathSize (Path);
  for (Index = 0; Index < Count; ++Index) {
    if ((Entries[Index].Option.FilePath != NULL) &&
        (GetDevicePathSize (Entries[Index].Option.FilePath) == Size) &&
        (CompareMem (Entries[Index].Option.FilePath, Path, Size) == 0))
    {
      return TRUE;
    }
  }

  return FALSE;
}

STATIC
VOID
AutoDetectOnVolume (
  IN EFI_HANDLE                       Volume,
  IN EFI_SIMPLE_FILE_SYSTEM_PROTOCOL  *FileSystem,
  IN OUT WINX_CUSTOM_BOOT_ENTRY       *Entries,
  IN OUT UINTN                        *EntryCount
  )
{
  EFI_FILE_PROTOCOL         *Root;
  EFI_DEVICE_PATH_PROTOCOL  *DevicePath;
  EFI_STATUS                Status;
  UINTN                     Index;
  BOOLEAN                   IsPe;
  CHAR16                    PeName[64];
  CONST CHAR16              *Name;
  CONST WINX_AUTO_LOADER    *Loader;

  Root = NULL;
  Status = FileSystem->OpenVolume (FileSystem, &Root);
  if (EFI_ERROR (Status) || (Root == NULL)) {
    return;
  }

  // WinPE install media (see winpe/installer/): a volume carrying the marker, the installer folder or a
  // boot.wim is an installer, not an installed OS. It is listed as its own manual entry; nothing is ever
  // booted or installed automatically.
  // Only a boot.wim marks a volume as WinPE media. The marker file and the winx-install folder are
  // installer DATA: they sit on the same card volume as an installed Windows' boot files, and treating
  // them as proof of WinPE labelled that Windows "WinPE installer" (while the real WinPE paths, which
  // are listed separately by mWinPeLoaders, were not found at all).
  IsPe = PathExists (Root, L"\\sources\\boot.wim");

  // The list is mAutoLoaders followed by mWinPeLoaders.
  for (Index = 0; (Index < ARRAY_SIZE (mAutoLoaders) + ARRAY_SIZE (mWinPeLoaders)) && (*EntryCount < WINX_ENTRY_MAX_COUNT); ++Index) {
    Loader = (Index < ARRAY_SIZE (mAutoLoaders)) ? &mAutoLoaders[Index] : &mWinPeLoaders[Index - ARRAY_SIZE (mAutoLoaders)];
    if (!LoaderIsRegularFile (Root, Loader->Path)) {
      continue;
    }

    DevicePath = FileDevicePath (Volume, Loader->Path);
    if (DevicePath == NULL) {
      continue;
    }

    if (HasEntryForPath (Entries, *EntryCount, DevicePath)) {
      FreePool (DevicePath);
      continue;
    }

    Name = Loader->Name;
    if (IsPe && (Loader->Category == WinxBootCategoryWindows)) {
      UnicodeSPrint (PeName, sizeof (PeName), L"WinPE installer (manual) - %s", Loader->Path);
      Name = PeName;
    }

    Status = EfiBootManagerInitializeLoadOption (
               &Entries[*EntryCount].Option,
               LoadOptionNumberUnassigned,
               LoadOptionTypeBoot,
               LOAD_OPTION_ACTIVE,
               (CHAR16 *)Name,
               DevicePath,
               NULL,
               0
               );
    FreePool (DevicePath);
    if (EFI_ERROR (Status)) {
      EfiBootManagerFreeLoadOption (&Entries[*EntryCount].Option);
      continue;
    }

    Entries[*EntryCount].Category = Loader->Category;
    ++*EntryCount;
  }

  Root->Close (Root);
}

EFI_STATUS
WinxBootEntriesLoad (
  OUT WINX_CUSTOM_BOOT_ENTRY  **Entries,
  OUT UINTN                   *EntryCount
  )
{
  EFI_STATUS                       Status;
  EFI_HANDLE                       *Handles;
  UINTN                            HandleCount;
  UINTN                            Index;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL  *FileSystem;
  WINX_CUSTOM_BOOT_ENTRY           *LoadedEntries;
  UINTN                            LoadedCount;

  if ((Entries == NULL) || (EntryCount == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  *Entries = NULL;
  *EntryCount = 0;
  Handles = NULL;
  HandleCount = 0;
  LoadedEntries = AllocateZeroPool (sizeof (*LoadedEntries) * WINX_ENTRY_MAX_COUNT);
  if (LoadedEntries == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  Status = gBS->LocateHandleBuffer (
                 ByProtocol,
                 &gEfiSimpleFileSystemProtocolGuid,
                 NULL,
                 &HandleCount,
                 &Handles
                 );
  if (EFI_ERROR (Status)) {
    if (Handles != NULL) {
      FreePool (Handles);
    }
    FreePool (LoadedEntries);
    return Status;
  }

  LoadedCount = 0;
  for (Index = 0; Index < HandleCount; ++Index) {
    FileSystem = NULL;
    if (!EFI_ERROR (gBS->HandleProtocol (Handles[Index], &gEfiSimpleFileSystemProtocolGuid,
                                         (VOID **)&FileSystem)) && (FileSystem != NULL))
    {
      ReadManifestFromVolume (Handles[Index], FileSystem, LoadedEntries, &LoadedCount);
    }

    if (LoadedCount >= WINX_ENTRY_MAX_COUNT) {
      break;
    }
  }

  // Second pass: auto-detect after the manifest so manifest names win on duplicates.
  for (Index = 0; (Index < HandleCount) && (LoadedCount < WINX_ENTRY_MAX_COUNT); ++Index) {
    FileSystem = NULL;
    if (!EFI_ERROR (gBS->HandleProtocol (Handles[Index], &gEfiSimpleFileSystemProtocolGuid,
                                         (VOID **)&FileSystem)) && (FileSystem != NULL))
    {
      AutoDetectOnVolume (Handles[Index], FileSystem, LoadedEntries, &LoadedCount);
    }
  }

  if (Handles != NULL) {
    FreePool (Handles);
  }

  if (LoadedCount == 0) {
    FreePool (LoadedEntries);
    return EFI_NOT_FOUND;
  }

  *Entries = LoadedEntries;
  *EntryCount = LoadedCount;
  return EFI_SUCCESS;
}

VOID
WinxBootEntriesFree (
  IN WINX_CUSTOM_BOOT_ENTRY  *Entries,
  IN UINTN                   EntryCount
  )
{
  UINTN  Index;

  if (Entries == NULL) {
    return;
  }

  for (Index = 0; Index < EntryCount; ++Index) {
    EfiBootManagerFreeLoadOption (&Entries[Index].Option);
  }

  FreePool (Entries);
}
