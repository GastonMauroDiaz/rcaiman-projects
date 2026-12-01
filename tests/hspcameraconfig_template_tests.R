# SPDX-License-Identifier: GPL-3.0-or-later
args <- commandArgs(trailingOnly = TRUE)
folder <- tempfile("hsp_templates_")
dir.create(folder)
stopifnot(system2(args[1], shQuote(folder)) == 0)

assignment <- function(expr, name) {
  is.call(expr) && identical(expr[[1]], as.name("<-")) &&
    identical(expr[[2]], as.name(name))
}
metadata <- file.path(folder, "test_metadata.R")
writeLines('metadata_rules <- list(model = list(group = "IFD0", tag = "Model",
             label = "Model", expected = "Test camera"))', metadata)
for (name in c("normalized", "canon", "lang", "unsafe", "literal")) {
  script <- file.path(folder, paste0(name, ".R"))
  expressions <- parse(file = script)
  text <- readLines(script, warn = FALSE)
  stopifnot(!any(grepl("build_registry_entry|reviewed <-|preview_legacy_geometry", text)),
            sum(grepl('^# help\\(', text)) >= 6L)
  env <- new.env(parent = globalenv())
  eval(expressions[[which(vapply(expressions, assignment, FALSE, "legacy"))]], env)
  if (name == "unsafe") {
    stopifnot(grepl("not executed", env$legacy$geometry_expression))
    next
  }
  if (name == "literal") {
    stopifnot(identical(env$legacy$file_name, 'Canon_@@SOURCE_HASH@@_"quoted".conf'))
    next
  }
  if (!requireNamespace("rcaiman.registry", quietly = TRUE) ||
      !requireNamespace("rcaiman", quietly = TRUE)) next
  # The unedited draft must fail naturally on missing constructor arguments or paths,
  # without creating an entry snapshot or executing imported expressions.
  untouched <- new.env(parent = globalenv())
  error <- tryCatch(suppressWarnings(sys.source(script, envir = untouched)), error = conditionMessage)
  stopifnot(is.character(error), !length(list.files(folder, pattern = "registry_entry[.]yaml$")))

  # Complete the native calls structurally for controlled interoperability tests.
  # These changes are test data, not generated guesses or a second registry builder.
  snapshot <- file.path(folder, paste0(name, ".yaml"))
  for (expr in expressions) {
    if (assignment(expr, "path")) expr[[3]] <- metadata
    for (id in c("band_spec_id", "geometry_spec_id", "radiometry_spec_id")) {
      if (assignment(expr, id)) expr[[3]] <- id
    }
    if (assignment(expr, "my_entry")) {
      call <- as.list(expr[[3]])
      ctor <- as.character(call[[1]])
      if (ctor == "new_registry_entry") {
        call$body <- "Test body"
        call$lens <- "Test lens"
      } else if (ctor == "add_signature") {
        call$dim <- c(4000L, 3000L)
      } else if (ctor == "add_geometry_spec" && name == "lang") {
        call$parameters <- quote(rcaiman::fix_projection_coef(projection_parameters))
      } else if (ctor == "add_radiometry_spec" && name != "lang") {
        parameters <- eval(call$parameters, env)
        stopifnot(all(grepl("^APERTURE_", names(parameters))))
        # Explicit test apertures inside the retained source intervals.
        apertures <- if (name == "canon")
          c(2.8, 3.2, 3.5, 4, 4.5, 5, 5.6, 6.3, 7.1, 8, 9, 10, 11, 13, 14, 16, 18, 20, 22) else 5
        stopifnot(length(parameters) == length(apertures))
        names(parameters) <- as.character(apertures)
        for (i in seq_along(parameters)) {
          names(parameters[[i]]) <- "Blue"
          coefficients <- parameters[[i]][[1]]
          theta <- c(0, .5, 1)
          expected <- vapply(theta, function(z) sum(coefficients * z^(seq_along(coefficients) - 1)), 0.0)
          actual <- rcaiman::calc_relative_response(theta, "free_form_polynomial",
                                                   coefficients, units = "radian")
          stopifnot(isTRUE(all.equal(actual, expected)))
        }
        call$parameters <- parameters
      }
      expr[[3]] <- as.call(call)
    }
    if (is.call(expr) && identical(expr[[1]], as.name("export_registry_snapshot"))) {
      call <- as.list(expr)
      stopifnot(is.character(call$file), grepl("_registry_entry[.]yaml$", call$file))
      call$file <- snapshot
      expr <- as.call(call)
    }
    eval(expr, env)
  }
  restored <- rcaiman.registry::read_registry_snapshot(snapshot)
  comparison <- all.equal(env$my_entry, restored, tolerance = 1e-14)
  if (!isTRUE(comparison)) stop(paste(name, paste(comparison, collapse = "\n")))
}
stopifnot(startsWith(normalizePath(folder, winslash = "/"),
                    paste0(normalizePath(tempdir(), winslash = "/"), "/")))
unlink(folder, recursive = TRUE)
cat("Sequential templates, contextual help and registry interoperability passed\n")
