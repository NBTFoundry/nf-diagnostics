# Fault code titles per language

One SQLite database per language, made from the 4.39.20 diagnostic data set
(`DiagDocDb.sqlite`, tables `XEP_FAULTCODES`, `XEP_REFFAULTLABELS`,
`XEP_FAULTLABELS`, `XEP_ECUVARIANTS`, `XEP_ECUGROUPS`). Every file has the
same rows, in the same order of ids:

| column | |
| --- | --- |
| `fault_id` | the code's row in `XEP_FAULTCODES` |
| `label_id` | its row in `XEP_FAULTLABELS`, the id another language is looked up by |
| `address` | the unit's diagnostic address, NULL for a variant without one |
| `code` | the fault code as the data set stores it, decimal, 24 bits |
| `title` | the title in this language |

183,091 rows (183,088 French, 183,051 Portuguese: the rest have no title).

Two files are English in this data set — `id` and `zh-tw` — and `el` is
about half English; the others are translated. `en` is the one the
application embeds today; `tools/make_fault_text.py [file]` writes
`src/generated/fault_text.cpp` from any of them.

The files are in git LFS, so a plain clone gets pointers:

```sh
git lfs pull -I data/fault_text
```

## Package assets

`assets/<language>.sqlite.zst` are what the application reads from
`NBT_ASSETS_DIR`: one compressed database of `fault(address, code, title)`,
deduplicated over the variants, with no ids. `en`, `de`, `fr`, `it`, `es`,
`zh-cn`, `ja`, `cs`, `pl`, `pt`, `ru` and `ko` are packaged, and the application falls back to
`en` when the language it wants has no file. Regenerate with
`tools/make_fault_assets.py` (`make fault-assets`) after the databases
change; they are in git LFS too.
