#pragma once
// Read both packed Switch 2 labels and the older fixed-size name table.
// All title art belongs to this session. Keep the memory cost independent of save size.
using Art = std::shared_ptr<vector<unsigned char>>;
static bool unpackLabels(const unsigned char *src, size_t n, void *out, size_t cap) {
  if (!n || n > 65536 || !cap || cap > 65536)
    return false;
  z_stream z{};
  z.next_in = const_cast<Bytef *>(src);
  z.avail_in = n;
  z.next_out = static_cast<Bytef *>(out);
  z.avail_out = cap;
  if (inflateInit2(&z, -MAX_WBITS) != Z_OK)
    return false;
  bool ok = inflate(&z, Z_FINISH) == Z_STREAM_END && z.total_out == cap && z.total_in == n;
  inflateEnd(&z);
  return ok;
}
static string displayName(string s) {
  for (char &c : s)
    if ((unsigned char)c < 32)
      c = ' ';
  while (!s.empty() && s.back() == ' ')
    s.pop_back();
  return s;
}
struct Title {
  string name, version, english;
  Art art;
};
#ifdef __SWITCH__
static void readName(NacpStruct &data, Title &title) {
  if (data.titles_data_format > 1)
    return;
  auto table = std::make_unique<NacpLanguageEntry[]>(32);
  const int count = data.titles_data_format ? 32 : 16;
  if (count == 32) {
    const auto &block = data.lang_data.compressed_data;
    if (block.buffer_size > sizeof block.buffer ||
        !unpackLabels(block.buffer, block.buffer_size, table.get(), 32 * sizeof *table.get()))
      return;
    memcpy(data.lang_data.lang, table.get(), sizeof data.lang_data.lang);
    data.titles_data_format = 0;
  } else
    memcpy(table.get(), data.lang_data.lang, sizeof data.lang_data.lang);
  auto get = [](const NacpLanguageEntry &e) {
    return displayName(string(e.name, strnlen(e.name, sizeof e.name)));
  };
  NacpLanguageEntry *preferred = nullptr;
  if (R_SUCCEEDED(nacpGetLanguageEntry(&data, &preferred)) && preferred)
    title.name = get(*preferred);
  for (int i = 0; i < count; i++) {
    auto name = get(table[i]);
    if (i < 2 && title.english.empty())
      title.english = name;
    if (title.name.empty())
      title.name = name;
  }
  // The bundled face covers Latin and Cyrillic. Prefer a readable alternate label.
  if (!title.english.empty() &&
      std::any_of(title.name.begin(), title.name.end(), [](unsigned char c) { return c >= 0xe3; }))
    title.name = title.english;
}
static Title lookup(uint64_t id, NsApplicationControlData &data, size_t &budget) {
  Title title;
  for (int i = 0; i < 3; i++) {
    memset(&data, 0, sizeof data);
    u64 bytes = 0;
    Result rc = i == 1 ? nsGetApplicationControlData(NsApplicationControlSource_Storage, id, &data,
                                                     sizeof data, &bytes)
                       : nsGetApplicationControlData2(i == 0 ? NsApplicationControlSource_Storage
                                                             : NsApplicationControlSource_StorageOnly,
                                                      id, &data, sizeof data, 1, 0, &bytes, nullptr);
    if (R_FAILED(rc) || bytes < sizeof data.nacp || bytes > sizeof data)
      continue;
    if (title.name.empty())
      readName(data.nacp, title);
    auto &v = data.nacp.display_version;
    if (title.version.empty())
      title.version = displayName(string(v, strnlen(v, sizeof v)));
    size_t n = bytes - sizeof data.nacp;
    if (!title.art && n > 4 && n <= budget && data.icon[0] == 255 && data.icon[1] == 216) {
      title.art = std::make_shared<vector<unsigned char>>(data.icon, data.icon + n);
      budget -= n;
    }
    if (!title.name.empty() && (title.art || budget < 4096))
      break;
  }
  return title;
}
#endif
