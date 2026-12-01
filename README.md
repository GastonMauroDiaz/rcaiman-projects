# rcaiman-projects <img src="assets/branding/rcaiman-icon/7x/icon@7x.png" align="right" width="120" height="120" alt="rcaiman suite logo" />

**The graphical workbench of the rcaiman suite.**

rcaiman-projects is a desktop application for organizing and inspecting canopy
image analysis projects. It connects RAW photographs, processed images, masks,
point annotations and R scripts through explicit collection relationships. Scientific 
workflow scripts run in R or RStudio, while the workbench provides the visual 
environment around them.

![rcaiman-projects showing the demo project with Swipe comparison, point annotations, an attribute table and a histogram](assets/screenshots/demo-workbench.png)

*Inspecting point attributes and comparing a canopy image with its binary mask
in Swipe mode.*

## Working with images and collections

- Extract sensor TIFFs and acquisition metadata from RAW photographs.
- Validate acquisition metadata against a registry entry, review mismatches
  explicitly and save validation reports.
- Inspect TIFF bands, histograms and image overlays. Compare results with split
  views, synchronized navigation, flicker and a manual Swipe mode.
- Create and edit point layers and binary masks. Generate sampling grids,
  select points by mask and inspect their attributes.
- Organize collections by role and preprocessing level. Explore their image
  frames and processing relationships in the collection graph, and check their
  declared references.
- Measure distances and angles in image pixels, and use a triangle's
  circumcircle to inspect its center and radius.

## The rcaiman suite

- [rcaiman](https://github.com/GastonMauroDiaz/rcaiman) is the core R toolbox for
  preprocessing and analysis of canopy photographs. It can be used independently
  of this application.
- [rcaiman.registry](https://github.com/GastonMauroDiaz/rcaiman.registry) provides
  calibration helpers and manages equipment specifications.
- [rcaiman.registry.data](https://github.com/GastonMauroDiaz/rcaiman.registry.data)
  distributes calibration records for reuse.

rcaiman-projects complements these packages with project organization, RAW
extraction, visual inspection and interactive inputs. R is not required just to
open the application or inspect a project. Install the R packages separately to
run the scientific scripts.

## Validation against registry entries

A preprocessed image collection can declare a registry entry snapshot containing
the metadata rules for its intended equipment specifications. The application
checks the associated RAW files against those rules, distinguishing exact matches
from discrepancies that require explicit review.

Reviews and collection validation reports preserve the decisions made. File
hashes in the reports identify the RAW files, preprocessed images and registry
snapshot that were checked, allowing changes since validation to be detected.
This validates correspondence with the declared metadata rules, not the
scientific accuracy of the calibration itself.

## Download for Windows

See [Releases](https://github.com/GastonMauroDiaz/rcaiman-projects/releases) for
portable Windows x64 packages.

1. Download and extract the entire ZIP into a folder where you have write
   permission.
2. Run `rcaiman-projects.exe` from that folder.
3. Keep the executable together with all supplied files and subfolders.

Do not run it from inside the ZIP or copy the executable alone. The portable
package includes the Qt runtime, RAW/TIFF dependencies and ExifTool. Qt Creator
and a separate Qt installation are not needed to run it.

## Try an example project

Open **Help > Example projects...** and create a working copy of **demo**.
It includes a RAW photograph from the same camera system used in the rcaiman
core example, together with scripts that use the specifications bundled with
that package.

1. Open **Collection graph...** and select collections to inspect their
   connections.
2. Click **Extract** to generate the sensor TIFF and acquisition metadata.
3. Open the numbered scripts in R or RStudio, using the project folder as the
   working directory. Read and execute them section by section, in order.
4. Return to the workbench to inspect the images, masks and points as they are
   generated.

The separate **calibration_with_the_simple_method** example provides templates
for geometric calibration, radiometric calibration and radiometric
cross-calibration. Each example includes its own guide.

For navigation and editing gestures, see **Help > Interaction shortcuts...**
inside the application.

## Projects remain ordinary folders

The filesystem is the source of truth. Projects contain TIFF images, CSV point
sets, R scripts and YAML metadata, rather than a proprietary project database.
Collections can declare an image frame, a previous preprocessing level and
sources used to build their contents.

You can work on these files from R and inspect the generated results in
rcaiman-projects. Keep the declared relationships and folder conventions in mind
when renaming or reorganizing a project.

## Build from source

The application is written in C++ with Qt 6, LibRaw, libtiff and yaml-cpp.
See [INSTALL.md](INSTALL.md) for dependencies, build instructions and Windows
portable packaging.

## Feedback and credits

Report bugs and discuss improvements through
[GitHub Issues](https://github.com/GastonMauroDiaz/rcaiman-projects/issues).
For a bug report, include the application version, operating system and steps
to reproduce it. Logs and a small example project are helpful when available.

See [About](assets/branding/about.md) for authorship, scientific advice, early
testing contributions and the acknowledgment of AI-assisted development.

## License

rcaiman-projects is free software under the GNU General Public License,
version 3 or later. See [COPYING](COPYING).

Third-party acknowledgments and licenses are available in the application's
**About > Third-party licenses...** dialog and in
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
