# Point CSV interoperability tests

`data/points_v3_numeric.csv` is an unchanged copy of the user-provided `test.csv`,
generated with core v3 `write_points()`. It contains 100 points and these columns:
`x,y_down,col,row,Red,Green,Blue,mask 10,ratio with sky_cie`.
The mask column is logical; the ratio column contains 87 `NA`, two positive `Inf`
and 11 finite numbers. Two column names contain spaces.

`pointcollection_fixture_tests` verifies the schema, all 900 values,
cell-center/index correspondence, and two save/reload paths: unchanged points and
one moved point. Additional columns (including `col,row`) remain script-provided
attributes; editing coordinates does not recompute them. The fixture is never
overwritten. Existing `pointcollection_tests` still cover legacy-header rejection.

When CMake can find `Rscript` (or `RSCRIPT_EXECUTABLE` is set), CTest also runs
`pointcollection_r_roundtrip_tests`. This uses R base `read.csv()` and `identical()`
to check both generated files, including column types, missing and infinite values.
It checks names both verbatim (`check.names = FALSE`) and with R's default name
normalization. It does not load rcaiman.
R is optional and is not a dependency of the application or the C++ tests.

This fixture covers the intended numeric/logical workflow. It does not test textual
attributes, embedded quotes/newlines, negative infinity, NaN or full double precision.

# Registry snapshot interoperability tests

`data/registry_snapshot_v4.yaml` is an unchanged copy (apart from line endings) of
the user-provided `img_l1/registry_entry.yaml`, exported by rcaiman.registry
0.2.0.9000 on 2026-10-28. It contains 18 metadata rules and no geometry or
radiometry specification. It is embedded only in `metadataregistry_tests`, so
the tests do not depend on the original file, a source checkout path or R.

The tests check every rule field, collection eligibility, schema 2 compatibility,
unsupported and missing versions, and malformed rules. Existing tests also check
draft round trips and the generated R snippet.

# HSP camera config templates

`data/hsp_configs` contains the two user-provided Canon configs (with normalized
line endings) and the normalized-radius example supplied in the conversation.
`hspcameraconfig_tests` checks restricted polynomial parsing, the radial scale
heuristic, all 19 aperture branches, filename-derived instrument suggestions,
property escapes, unsupported expressions and preservation of original bytes.
Expressions are never evaluated; the importer does not require R.

When Rscript is available, `hspcameraconfig_r_template_tests` parses the sequential
templates and checks the contextual help references and absence of wrappers.
If the rcaiman and rcaiman.registry packages are installed, it verifies that an
unedited draft stops naturally at missing constructor arguments or paths, then
completes the calls with controlled test data, exports/reloads snapshots and
checks polynomial predictions in radians. The C++ tests also verify portable
project-relative paths and that multiple metadata snippets are not selected
arbitrarily.
These controlled test assignments are not generated defaults: apertures, bands,
identity rules and decoder alignment remain the user's decisions.
