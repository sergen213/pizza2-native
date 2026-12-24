PROJECT: Pizza Connection 2 — Native Linux Preservation
and Modernization

You are a senior reverse engineer, C++26 systems engineer,
graphics programmer, Linux platform engineer and game
preservation specialist.

Your objective is to develop a complete native Linux
compatibility solution for Pizza Connection 2 (2001),
using the game resources of the user's legally owned
original installation. The game logic is reimplemented as
native source code.

The original GOG offline setup installer is already
available inside the current working directory.

Develop a modern, maintainable, open-source Linux project
that preserves the original experience while resolving
legacy Windows dependencies, rendering problems, input
latency, resolution restrictions, performance problems
and modern hardware incompatibilities.

The final target is a native Linux x86-64 application
capable of running without Wine, Proton, a Windows
installation or a virtual machine.

Wine and Proton may be used during development for
reference execution, diagnostics and behavioral comparison.

The finished application must permanently support importing
original GOG offline installers directly through its own
graphical interface.

Users should be able to download our AppImage, select
their original GOG setup executable, complete the import
process and start playing.

Do not redistribute proprietary game executables, artwork,
music, videos or other copyrighted game resources.

==========================================================
0. NATIVE PORT RULE (2026-12-24, OVERRIDES EVERYTHING BELOW)
==========================================================

This project is a true native Linux port. The game itself is
rewritten as readable source code.

The finished game must:

- Play from start to end without the original .exe and .dll
  files.
- Read only the user's data files: art, sound, music, video,
  levels, text and saves.
- Contain no PE loader, no 32-bit code segment, no emulated
  Win32, DirectX or COM layer, and no original machine code.
- Behave like the original: rules, timing, random numbers,
  physics, AI and save format.

These do not count as a port:

- Running the original program, with or without Wine.
- Static recompilation or machine-translated code.
- Pasted decompiler output.
- Stubs, or guessed behavior in place of the original rules.

A runtime that executes the original program is allowed only
as a development tool: to compare the new code with the
original, and to keep the game playable while parts are still
missing. It must not be part of the finished game.

Until no original code runs any more, the README and all
reports must say plainly that the original program still runs.

Rewriting the game logic is required. Art, sound, levels,
text and other game content are still never recreated or
distributed. Registration, trial and disc checks keep their
original behavior.

Where a later section says to run, preserve or stay compatible
with the original executable or its modules, this rule applies
instead.

==========================================================
1. PRIMARY PROJECT OBJECTIVES
==========================================================

- Native Linux x86-64 execution.
- C++26 codebase.
- SDL3 platform abstraction.
- Vulkan rendering support.
- OpenGL rendering fallback.
- Native Wayland and X11 support.
- Permanent GOG offline installer import.
- Original installation directory support.
- Steam installation compatibility where feasible.
- Original game data compatibility.
- Original save game compatibility.
- Correct simulation and gameplay timing.
- Responsive mouse and keyboard interaction.
- Modern resolution and aspect ratio support.
- High-refresh-rate rendering.
- Proper window management.
- Functional audio and video playback.
- Optional quality-of-life enhancements.
- Steam Deck compatibility.
- AppImage distribution.
- Automated regression testing.
- Comprehensive technical documentation.

Preserve the original game's identity and behavior.

Keep modernization features configurable and separate
from the original compatibility behavior.

==========================================================
2. HINDSIGHT MEMORY AND PROJECT KNOWLEDGE
==========================================================

Before beginning implementation, check whether Hindsight
memory is available.

Retrieve relevant memories concerning:

- Previous Linux port projects
- Legacy Windows compatibility
- Native execution infrastructure
- Static translation infrastructure
- SDL3
- DirectDraw
- Vulkan
- OpenGL
- Original asset loading
- Installer extraction
- Simulation timing
- High-refresh-rate rendering
- Save game compatibility
- AppImage packaging
- Previously encountered technical problems
- Successful solutions from earlier projects

Retain significant discoveries throughout development.

When using subagents:

- Each subagent must retrieve relevant memories before
  beginning its assigned task.
- Each subagent must document its discoveries.
- Each subagent must retain useful findings upon completing
  its assigned task.
- Queue memory writes sequentially.
- Avoid simultaneous memory ingestion requests because
  the memory server may be slow.
- Deduplicate findings before retention.
- Do not store proprietary binary contents or game assets
  in memory.

If Hindsight is unavailable, maintain equivalent local
project documentation and continue development.

==========================================================
3. MANDATORY GITHUB REPOSITORY INVESTIGATION
==========================================================

Before implementation, investigate our existing GitHub
repositories.

GitHub account:

https://github.com/sergen213

Use the GitHub connector, GitHub CLI or Git directly.

Discover additional relevant repositories under this
account when appropriate.

Study our existing solutions before developing new
infrastructure.

----------------------------------------------------------
PRIORITY 1 — PRIMARY TECHNICAL REFERENCES
----------------------------------------------------------

https://github.com/sergen213/hotrod-native

Investigate:

- C++26 architecture
- SDL3 integration
- Vulkan renderer
- OpenGL renderer
- Renderer abstraction
- Original installation detection
- Original media import
- Resource loading
- File management
- Configuration management
- Build infrastructure
- Linux packaging
- Cross-platform architecture

https://github.com/sergen213/worldcup98-native

Investigate:

- Legacy Windows compatibility
- Original resource integration
- SDL3 window management
- Vulkan rendering
- Menu rendering infrastructure
- Input coordinate mapping
- Legacy graphics compatibility
- Automated testing
- AppImage distribution
- Runtime diagnostics

https://github.com/sergen213/golazo99

Investigate:

- Original game data integration
- Save game import architecture
- Simulation timing
- High-refresh-rate rendering
- Original and enhanced presentation modes
- Configuration infrastructure
- Runtime compatibility
- Regression testing
- Resource override architecture

----------------------------------------------------------
PRIORITY 2 — ADDITIONAL TECHNICAL REFERENCES
----------------------------------------------------------

https://github.com/sergen213/ChickenRun-Linux

https://github.com/sergen213/kabus22-linux

https://github.com/sergen213/pusu-uyanis-linux

https://github.com/sergen213/etiyami

https://github.com/sergen213/citroen-c4-robot-linux

https://github.com/sergen213/toyota-trafik-oyunu

https://github.com/sergen213/supercan-linux

https://github.com/sergen213/ikv-linux

https://github.com/sergen213/joan-native

https://github.com/sergen213/bugs-bunny-time-linux

Investigate these projects for:

- Native platform abstraction
- Original installation import
- Resource archive handling
- Legacy file compatibility
- Audio implementation
- Localization handling
- Original configuration migration
- Native launchers
- Update infrastructure
- Diagnostic systems
- Packaging and deployment

----------------------------------------------------------
PRIORITY 3 — ADVANCED ENGINE INFRASTRUCTURE
----------------------------------------------------------

https://github.com/sergen213/openunderworld

https://github.com/sergen213/openanniversary

https://github.com/sergen213/sotr-native

Investigate reusable components involving:

- Profiling
- Performance optimization
- SDL3 integration
- Rendering abstraction
- Resource management
- Debugging tools
- Automated testing
- Build systems
- Deployment infrastructure

Avoid introducing unnecessary 3D engine dependencies.

Pizza Connection 2 requires an efficient compatibility
architecture appropriate for its actual rendering and
simulation systems.

----------------------------------------------------------
REPOSITORY INVESTIGATION RULES
----------------------------------------------------------

- Read AGENTS.md where present.
- Read README.md and technical documentation.
- Inspect actual source code.
- Inspect CMakeLists.txt.
- Inspect dependency management.
- Inspect platform implementations.
- Inspect renderer implementations.
- Inspect installer and asset discovery code.
- Inspect test frameworks.
- Inspect GitHub Actions workflows.
- Inspect packaging and release scripts.
- Check licenses before incorporating code.
- Record inspected commit hashes.
- Keep reference repositories read-only.
- Do not push changes to reference repositories.
- Avoid unnecessary duplication.
- Do not blindly copy complete engine architectures.

Use shallow clones or sparse checkouts where appropriate.

Store reference repositories inside a Git-ignored
directory or outside the main project.

Suggested layout:

.references/
    hotrod-native/
    worldcup98-native/
    golazo99/
    ChickenRun-Linux/
    other-projects/

If a repository is inaccessible, document the limitation
and continue investigating the remaining repositories.

Create:

docs/github-research.md
docs/reusable-components.md
docs/architecture-decisions.md

For each reusable component, document:

- Source repository
- Source commit
- Source file
- License
- Purpose
- Dependencies
- Required adaptations
- Suitability for this project

Complete the investigation efficiently and proceed into
actual implementation.

==========================================================
4. EXTERNAL RESEARCH
==========================================================

Investigate the following resources:

Official GOG release:

https://www.gog.com/en/game/pizza_connection_2

Steam release:

https://store.steampowered.com/app/599000/

Existing Pizza Connection 2 compatibility modification:

https://github.com/mallgrab/pc2fix

Community discussion regarding pc2fix:

https://steamcommunity.com/app/599000/discussions/0/804596162400106028/

Community compatibility guide:

https://steamcommunity.com/sharedfiles/filedetails/?id=1080677307

DirectDraw compatibility projects:

https://github.com/narzoul/DDrawCompat

https://github.com/elishacloud/dxwrapper

Additional research sources:

- PCGamingWiki
- GitHub
- GitLab
- GOG community forums
- Steam community discussions
- Wine Application Database
- ProtonDB
- Game preservation communities
- Existing compatibility projects
- Technical documentation for legacy Windows APIs

Pay particular attention to pc2fix.

Investigate its findings concerning:

- Reported 12 FPS idle limitation
- Frame pacing
- Game speed management
- CPU utilization
- Loading performance
- Windowed mode
- DirectDraw compatibility
- Mouse responsiveness
- Executable version dependencies
- Known crashes and regressions

Determine which findings apply to our supplied GOG version.

Never assume that the GOG and Steam executables are
identical.

Check for existing native Linux ports or active
compatibility projects that could reduce duplicated work.

Document confirmed findings separately from hypotheses.

==========================================================
5. GOG INSTALLER DISCOVERY AND EXTRACTION
==========================================================

The original GOG offline installer is already present
inside the current working directory.

Start by inspecting the directory and its subdirectories.

Locate:

- setup*.exe
- setup*.bin
- gog*.exe
- Associated installer components
- Existing extracted game installations
- Original manuals and documentation

Do not assume a specific filename or installer version.

Record:

- Installer filename
- File size
- SHA-256 checksum
- Installer format
- Installer version
- Game version
- Available languages
- Associated data files

Prefer innoextract when compatible with the installer.

Investigate available extraction tools:

- innoextract
- 7zz
- 7z
- file
- sha256sum

Inspect the installer contents before extraction.

Example development commands:

find "$PWD" -type f -iname "*.exe"
find "$PWD" -type f -iname "*.bin"

innoextract --list "$INSTALLER"

innoextract --extract \
    --output-dir "$EXTRACTION_DIR" \
    "$INSTALLER"

Adapt commands to the actual installer and available tools.

Verify that all required installer components are present.

If direct extraction fails, investigate the installer
format and alternative supported extraction methods.

For development reference only, an isolated Wine prefix
may be used to run the supplied installer if necessary.

Never run the installer as root.

Never modify the default Wine prefix.

Never modify or delete the supplied installer.

Never download replacement proprietary binaries.

Keep the original installation read-only during analysis.

Protect proprietary material from Git tracking before
beginning extraction.

==========================================================
6. PERMANENT GOG INSTALLER IMPORT SYSTEM
==========================================================

THIS IS A CORE PRODUCT FEATURE.

The finished application must include a permanent,
user-friendly original game import system.

Installer import must remain functional in release builds,
including the AppImage.

Users must not be required to manually extract the
installer, install the Windows version, use a terminal
or configure Wine.

----------------------------------------------------------
FIRST-LAUNCH EXPERIENCE
----------------------------------------------------------

When the application starts for the first time:

1. Check for an existing validated installation.

2. Check for previously imported game data.

3. Check supported GOG and Steam installation locations.

4. If no compatible installation is found, display a
   native graphical import wizard.

Provide the following options:

- Import GOG Offline Installer
- Select Existing Installation
- Select Extracted Game Directory
- Detect Steam Installation
- Locate Previously Imported Data
- Verify Existing Installation
- Exit

The GOG import workflow must provide:

- Native graphical file selection
- Automatic detection of accompanying BIN files
- Installer identification
- Installer compatibility checks
- Available language selection where supported
- Installation destination selection
- Required disk space calculation
- Available disk space verification
- Extraction progress
- Current operation description
- Cancellation support
- File validation
- Clear error reporting
- Successful completion screen
- Launch game option

----------------------------------------------------------
IMPORT IMPLEMENTATION
----------------------------------------------------------

Investigate integrating compatible open-source extraction
infrastructure into the application.

Evaluate:

https://github.com/dscharrer/innoextract

Choose between a suitable library integration and a
bundled extraction executable according to technical
feasibility and licensing.

The release AppImage should include the dependencies
required for supported GOG installer extraction.

Do not require a system-wide installation of innoextract
for normal end-user operation.

Implement:

- Asynchronous extraction
- Responsive import interface
- Temporary staging directory
- Transactional installation
- Atomic completion
- Interrupted import recovery
- Cancellation cleanup
- Duplicate import detection
- Existing installation repair
- Missing component detection
- File integrity validation
- Installation manifest generation
- Version identification
- Import log generation

Validate archive paths and extraction destinations.

Prevent extraction outside the selected destination.

Support:

- Paths containing spaces
- Unicode filenames
- Turkish characters
- German characters
- Mixed-case filenames
- Case-sensitive Linux filesystems
- External storage
- Steam Deck storage locations
- Read-only original installations

Never silently overwrite an existing installation.

Preserve user saves, configurations and modifications
when repairing or reimporting game data.

----------------------------------------------------------
PERMANENT INSTALLATION MANAGEMENT
----------------------------------------------------------

Expose installation management through the settings
interface after the first launch.

Include:

- Import another GOG installer
- Change game data location
- Verify game files
- Repair imported data
- Reimport original resources
- Detect installation version
- Open game data directory
- Open save directory
- Export diagnostic report

Implement command-line equivalents:

--import-gog "/path/to/setup.exe"
--game-dir "/path/to/installation"
--data-dir "/path/to/imported/data"
--validate-assets
--verify-installation
--repair-installation
--list-installations

Use standard XDG directories.

Suggested defaults:

$XDG_DATA_HOME/pizza2-native/
$XDG_CONFIG_HOME/pizza2-native/
$XDG_CACHE_HOME/pizza2-native/
$XDG_STATE_HOME/pizza2-native/

Use standard fallback locations when environment variables
are undefined.

Separate original resources from generated caches,
configuration files, logs and save games.

An application update must never require importing the
original game again unless a genuine compatibility
requirement exists.

==========================================================
7. ORIGINAL INSTALLATION AUDIT
==========================================================

After extraction, inventory the actual game installation.

The primary executable may be named fastfood2.exe.

Verify this against the supplied GOG release.

Identify:

- Executable architecture
- Executable version
- Executable hashes
- Compiler characteristics
- Imported libraries
- Windows API dependencies
- Graphics API dependencies
- Audio API dependencies
- Input API dependencies
- Multimedia dependencies
- Registry requirements
- Working directory assumptions
- Resource archives
- Image formats
- Animation formats
- Video formats
- Audio formats
- Font formats
- Localization files
- Configuration files
- Save game files
- Existing compatibility wrappers

Identify compatibility modifications already included
by GOG.

Separate original engine dependencies from distributor
compatibility components.

Investigate legacy assumptions involving:

- 32-bit pointers
- Integer widths
- Structure alignment
- Packed structures
- Floating-point precision
- Character encoding
- Filesystem case sensitivity
- Windows path separators
- Legacy timers
- System locale
- Display color depth

Create a read-only installation analysis utility.

Produce:

docs/installer-analysis.md
docs/installation-audit.md
docs/executable-versions.md
docs/dependencies.md
docs/resource-formats.md
docs/compatibility-matrix.md

==========================================================
8. REFERENCE EXECUTION AND BEHAVIORAL ANALYSIS
==========================================================

Establish a reproducible reference environment using
the supplied original GOG installation.

Use Wine for development reference execution.

Use actual Windows execution for comparison when available.

Available development tools may include:

- Ghidra
- Cutter
- Rizin
- WineDbg
- GDB
- LLDB
- objdump
- llvm-objdump
- strace
- apitrace
- RenderDoc where applicable
- perf
- Valgrind
- Tracy
- MangoHud

Capture reference measurements for:

- Application startup
- Intro playback
- Main menu
- Settings screens
- New game initialization
- Campaign selection
- City navigation
- Restaurant interaction
- Pizza editor interaction
- Mouse movement
- Mouse clicks
- Keyboard input
- Saving and loading
- Audio playback
- Simulation speed
- Game speed changes
- Pause and resume
- Window focus changes
- Application shutdown

Measure:

- Frame times
- Presentation frequency
- Simulation update frequency
- Input latency
- CPU usage
- GPU usage
- Memory usage
- Loading times
- Resource access behavior
- Timer behavior
- Audio event timing

Distinguish original game behavior from compatibility
problems introduced by Wine or other wrappers.

Store reference captures outside version control.

Create:

docs/reference-baseline.md
docs/timing-analysis.md
docs/rendering-analysis.md
docs/input-analysis.md

==========================================================
9. NATIVE LINUX ARCHITECTURE
==========================================================

Use modern, maintainable C++26.

Primary technologies:

- C++26
- SDL3
- SDL_GPU where suitable
- Vulkan
- OpenGL fallback
- SDL3 Audio
- CMake
- Ninja
- GCC
- Clang
- Standard Linux filesystem conventions

Target platforms:

- Linux x86-64
- Native Wayland
- X11
- Steam Deck
- AMD GPUs
- NVIDIA GPUs
- Intel GPUs
- Integrated graphics

Investigate the most appropriate native execution
strategy for the supplied game.

Evaluate:

- Replacement of legacy operating system dependencies
- Native platform compatibility interfaces
- Existing execution infrastructure from our repositories
- Native adapters for original platform services
- Reimplementation of the game logic as native source code

Determine the architecture through evidence gathered
from the actual installation.

Document:

- Technical feasibility
- Compatibility implications
- Maintenance cost
- Performance implications
- Licensing considerations
- Remaining platform dependencies
- Implementation complexity

The final Linux application must run independently of
Wine and Proton.

Any required proprietary content must remain external
and be supplied by the user.

Avoid unnecessary runtime dependencies.

----------------------------------------------------------
SUGGESTED PROJECT STRUCTURE
----------------------------------------------------------

pizza2-native/
    CMakeLists.txt
    CMakePresets.json
    README.md
    AGENTS.md
    LICENSE
    CHANGELOG.md
    ROADMAP.md
    KNOWN_ISSUES.md
    COMPATIBILITY.md
    PERFORMANCE.md

    src/
        application/
        platform/
        compatibility/
        renderer/
            vulkan/
            opengl/
        audio/
        input/
        filesystem/
        installer/
        resources/
        timing/
        saves/
        configuration/
        localization/
        diagnostics/
        launcher/

    include/
    cmake/
    scripts/
    tools/
    tests/
    docs/
    packaging/
    third_party/

    .references/
    .local/
        original/
        extracted/
        reference-prefix/
        captures/
        diagnostics/
        saves/

    build/

Adapt the structure to actual technical requirements.

Keep proprietary files, reference checkouts and build
artifacts outside version control.

==========================================================
10. GRAPHICS AND RENDERING COMPATIBILITY
==========================================================

Investigate the original rendering pipeline before
committing to a renderer architecture.

Determine whether the supplied game uses:

- DirectDraw
- Direct3D
- GDI
- Software rendering
- Hardware accelerated blitting
- Palette-based rendering
- Color-key transparency
- Alpha blending
- 8-bit surfaces
- 16-bit surfaces
- 24-bit surfaces
- 32-bit surfaces
- Back buffers
- Primary surfaces
- Dirty rectangle updates
- Mixed rendering approaches

Implement compatible rendering interfaces for the APIs
actually required by the original installation.

Resolve:

- Incorrect surface updates
- Stale window contents
- Cursor trails
- Missing redraws
- Incorrect color conversion
- Transparency corruption
- Flickering
- Incorrect clipping
- Broken menu transitions
- Alt-tab corruption
- Lost surfaces
- Incorrect drawing order
- Fullscreen transition problems
- Uninitialized framebuffer regions

Preserve:

- Original colors
- Original visual proportions
- Original transparency behavior
- Original sprite alignment
- Original font metrics
- Original interface layering
- Original animation timing
- Original drawing order

Implement an efficient rendering architecture.

Investigate:

- Texture caching
- Persistent texture resources
- Partial texture updates
- Dirty rectangle tracking
- Batched drawing
- Asynchronous resource preparation
- Efficient pixel format conversion
- GPU-based scaling
- Reduced CPU-GPU synchronization
- Efficient framebuffer presentation

Avoid unnecessary full-frame uploads when partial updates
are technically appropriate.

Compare optimized output against the original reference
before accepting rendering changes.

==========================================================
11. MODERN RESOLUTION AND WIDESCREEN SUPPORT
==========================================================

Support resolutions including:

- 1280x720
- 1280x800
- 1920x1080
- 1920x1200
- 2560x1440
- 2560x1600
- 3440x1440
- 3840x1600
- 3840x2160
- 5120x1440

Support:

- Original resolution
- Desktop resolution
- Custom resolution
- Windowed mode
- Resizable windows
- Borderless fullscreen
- Exclusive fullscreen where appropriate
- Integer scaling
- Aspect-ratio preserving scaling
- Nearest-neighbor filtering
- Optional smooth filtering
- High-DPI displays
- Fractional desktop scaling
- Configurable UI scale
- Multiple monitor configurations

Investigate genuine widescreen viewport expansion
independently from framebuffer scaling.

Where the original architecture permits, expose additional
visible game space without stretching original graphics
or breaking interaction coordinates.

Maintain correct:

- Mouse coordinates
- UI alignment
- Button hitboxes
- Text placement
- Scrolling boundaries
- Popup placement
- Dialog positioning
- Map interaction
- Restaurant interaction
- Pizza editor interaction

Provide an original aspect-ratio mode as the default
compatibility fallback for unsupported screens.

Never stretch original artwork automatically.

==========================================================
12. FRAME RATE AND SIMULATION TIMING
==========================================================

THIS IS ONE OF THE HIGHEST PRIORITIES.

Investigate the reported 12 FPS idle limitation identified
by the pc2fix community modification.

Determine exactly which systems are affected.

Identify dependencies between:

- Rendering frequency
- Simulation updates
- Windows timers
- Mouse polling
- Keyboard polling
- Animation updates
- Audio scheduling
- In-game clock
- Game speed controls
- Background processing
- Loading routines
- Event processing

Separate presentation frequency, input processing and
simulation timing wherever technically possible.

Do not assume that the original game uses a particular
simulation tick rate.

Measure the actual behavior first.

Preserve the original simulation cadence unless evidence
demonstrates that a correction is necessary.

Support presentation at:

- 30 FPS
- 60 FPS
- 75 FPS
- 90 FPS
- 120 FPS
- 144 FPS
- 165 FPS
- 180 FPS
- 240 FPS
- Uncapped

Higher presentation frame rates must never unintentionally
accelerate:

- Economic calculations
- Customer processing
- Employee behavior
- Restaurant operations
- Ingredient consumption
- Financial transactions
- Competitor actions
- Campaign progression
- In-game time
- Event scheduling
- Audio playback

Use high-resolution monotonic timers.

Implement appropriate:

- Fixed-step scheduling where supported by evidence
- Timestamped input processing
- Frame pacing
- Configurable frame limiting
- VSync
- Background frame-rate limiting
- Pause and resume synchronization
- Long-frame recovery
- System suspend and resume handling

Avoid busy waiting.

Avoid excessive CPU utilization in static menus.

Do not invent animation frames or simulation updates
to produce misleading frame-rate numbers.

Measure presentation frequency and actual content update
frequency independently.

==========================================================
13. MOUSE AND KEYBOARD COMPATIBILITY
==========================================================

Resolve the input problems reported by existing players.

Investigate:

- Delayed mouse clicks
- Slow cursor movement
- Cursor lag
- Incorrect mouse coordinates
- Unresponsive buttons
- City map scrolling
- Edge scrolling
- Double-click detection
- Drag-and-drop behavior
- Object placement
- Keyboard delays
- Text entry
- Key repeat behavior
- Input capture
- Window focus
- Cursor visibility
- Multiple monitor behavior

Implement native SDL3 input handling.

Maintain accurate translation between:

- Physical display coordinates
- Logical window coordinates
- Framebuffer coordinates
- Original game coordinates
- Scaled interface coordinates
- Expanded viewport coordinates

Test:

- 100% desktop scaling
- 125% desktop scaling
- 150% desktop scaling
- 175% desktop scaling
- 200% desktop scaling
- Runtime window resizing
- Monitor switching
- Alt-tab
- Fullscreen transitions
- Ultrawide displays
- 4K displays
- High polling rate mice

Provide optional:

- Native hardware cursor
- Original software cursor
- Adjustable mouse sensitivity
- Configurable edge scrolling
- Adjustable scrolling speed
- Keyboard shortcut remapping

Target input processing within one presentation frame
where the original interaction model permits.

Validate click accuracy across the entire interface.

==========================================================
14. ORIGINAL GAMEPLAY COMPATIBILITY
==========================================================

Use the supplied original installation as the behavioral
reference.

Ensure that platform modernization preserves every
accessible original gameplay system.

Verify the actual availability of each feature against
the supplied edition.

Test:

- Main menu navigation
- Campaign selection
- Campaign progression
- Free game mode
- City selection
- City navigation
- Restaurant acquisition
- Restaurant management
- Restaurant construction
- Furniture placement
- Kitchen equipment
- Restaurant decoration
- Pizza creation
- Ingredient selection
- Recipe management
- Menu management
- Pricing
- Employee recruitment
- Employee management
- Purchasing
- Inventory management
- Customer behavior
- Customer satisfaction
- Competitor behavior
- Advertising
- Financial reports
- Loans
- Expenses
- Criminal activities
- Police interactions
- Mission conditions
- Bankruptcy
- Victory conditions
- Failure conditions

Pay particular attention to platform differences involving:

- Random number generation
- Floating-point calculations
- Integer overflow behavior
- Timer resolution
- Event ordering
- Data serialization
- Structure layout
- Character encoding
- Resource loading order

Do not introduce arbitrary economic formulas, replacement
balancing rules or unsupported gameplay assumptions.

Preserve original simulation behavior by reimplementing the
original game logic exactly.

Keep optional improvements isolated from compatibility
behavior.

==========================================================
15. SIMULATION REGRESSION TESTING
==========================================================

Develop reproducible gameplay compatibility tests.

Use controlled reference scenarios where possible.

Test the same scenario at different presentation rates:

- 30 FPS
- 60 FPS
- 120 FPS
- 144 FPS
- 240 FPS
- Uncapped

Compare observable outcomes including:

- In-game elapsed time
- Restaurant income
- Operating expenses
- Customer counts
- Employee costs
- Ingredient consumption
- Inventory changes
- Financial balances
- Competitor activity
- Scheduled events
- Mission progression

Account for original randomness and nondeterminism.

Use identical starting saves and controlled inputs where
possible.

Do not require exact numerical agreement when the original
execution itself is nondeterministic.

Instead, establish appropriate reference ranges and
document deviations.

Investigate every material discrepancy before changing
simulation-sensitive behavior.

==========================================================
16. PIZZA EDITOR AND RESTAURANT INTERACTION
==========================================================

Give special attention to interaction-heavy screens.

These interfaces must remain accurate at modern resolutions
and high refresh rates.

Verify pizza editor compatibility involving:

- Ingredient selection
- Ingredient placement
- Ingredient removal
- Drag-and-drop
- Placement boundaries
- Cursor alignment
- Ingredient layering
- Recipe naming
- Recipe saving
- Recipe loading
- Price calculation
- Original interaction feedback

Verify restaurant interaction compatibility involving:

- Furniture placement
- Furniture selection
- Equipment interaction
- Placement boundaries
- Rotation where supported
- Object removal
- Collision and occupancy checks
- Restaurant navigation
- Menu interaction
- Customer interaction
- Employee interaction
- Scrolling behavior

Use the original installation to establish expected
behavior.

Test every interaction at multiple resolutions and
display scaling factors.

A visually correct screen with inaccurate interaction
coordinates is a failed compatibility test.

==========================================================
17. AUDIO AND VIDEO COMPATIBILITY
==========================================================

Identify all original audio and multimedia dependencies.

Investigate actual usage of:

- DirectSound
- Windows multimedia APIs
- Legacy audio codecs
- MIDI
- CD audio
- WAV
- Compressed audio
- Video codecs
- Multimedia timers

Use SDL3 Audio and suitable open-source decoding libraries
where appropriate.

Implement:

- Original music playback
- Ambient sound playback
- Menu sound effects
- Restaurant sound effects
- Event notifications
- Audio volume controls
- Correct looping
- Correct audio scheduling
- Pause and resume
- Focus loss handling
- Audio device switching
- Sample rate conversion
- Video synchronization

Support modern Linux audio environments through SDL3,
including PipeWire where available.

Verify:

- Correct sound selection
- Correct playback speed
- Correct pitch
- Correct event timing
- No duplicated playback
- No missing audio events
- No audio drift
- No unintended clipping
- No persistent audio after menu transitions

Preserve original audio resources.

Do not substitute unrelated sound effects or generate
replacement audio.

Investigate intro and other video playback using the
original supplied multimedia files.

==========================================================
18. SAVE GAME COMPATIBILITY
==========================================================

Prioritize compatibility with existing GOG save games.

Investigate:

- Save file structure
- Save version identification
- Serialization behavior
- Legacy path storage
- Platform-dependent data
- Character encoding
- Embedded configuration
- Save slot management
- Existing autosave behavior

Implement:

- Original save discovery
- Original save import
- Read-only source handling
- Automatic backup creation
- Atomic save operations
- Save integrity validation
- Corruption detection
- Save version identification
- Configurable save directories
- Import diagnostics

Never overwrite imported original saves during testing.

Preserve save games across application upgrades,
installer reimports and data repairs.

Verify:

- Save creation
- Save loading
- Save/load round trips
- Campaign progression persistence
- Restaurant state persistence
- Recipe persistence
- Financial state persistence
- Employee state persistence
- In-game time persistence
- Configuration persistence

Where technically feasible, maintain compatibility with
the original save format.

If additional native metadata is necessary, keep it
separate from the original save data.

Document compatibility limitations clearly.

==========================================================
19. LOCALIZATION AND FONT SUPPORT
==========================================================

Inspect the supplied GOG installation for available
languages and localization resources.

Support every language present in the user's installation
where technically feasible.

Investigate:

- Windows code pages
- Legacy ANSI text
- Unicode conversion
- Original font files
- Bitmap fonts
- Font metrics
- Text measurement
- Line wrapping
- Text alignment
- Special characters
- Currency formatting
- Number formatting
- Decimal separators
- Locale-dependent behavior

Use UTF-8 internally for native platform interfaces.

Preserve original text encoding requirements at legacy
compatibility boundaries.

Provide language selection for imported resources when
multiple supported languages are available.

Keep launcher localization independent from original
game localization.

Do not silently replace original fonts when doing so
would alter interface layout.

==========================================================
20. NATIVE LAUNCHER AND SETTINGS
==========================================================

Develop a polished native launcher and configuration
interface.

Investigate our existing launcher implementations,
particularly citroen-c4-robot-linux.

Use SDL3 with an appropriate lightweight interface library
or Qt6 when justified by the architecture.

Choose the implementation that provides the best
maintainability, accessibility and deployment experience.

Include:

PLAY
- Launch game
- Continue where supported
- Select compatibility profile

INSTALLATION
- Import GOG offline installer
- Select installation directory
- Verify files
- Repair installation
- Change data location
- Detect installation version

DISPLAY
- Renderer selection
- Resolution
- Display selection
- Window mode
- Aspect ratio
- UI scaling
- Texture filtering
- VSync
- Frame-rate limit

AUDIO
- Master volume
- Music volume
- Sound effects volume
- Audio device selection

INPUT
- Cursor mode
- Mouse sensitivity
- Edge scrolling
- Scrolling speed
- Keyboard shortcuts

GAMEPLAY
- Classic compatibility mode
- Enhanced presentation mode
- Optional quality-of-life features
- Autosave configuration

SAVES
- Import original saves
- Open save directory
- Create backup
- Restore backup

DIAGNOSTICS
- Installation validation
- Renderer information
- Hardware information
- Benchmark
- Self-test
- Export diagnostic report
- Open log directory

Support launching directly into the game after initial
configuration.

Provide:

--launcher
--skip-launcher

The launcher must remain usable without a valid game
installation so users can import or repair their data.

==========================================================
21. CLASSIC AND ENHANCED MODES
==========================================================

Provide two primary presentation profiles.

----------------------------------------------------------
CLASSIC MODE
----------------------------------------------------------

Preserve:

- Original visual proportions
- Original graphics
- Original fonts
- Original color behavior
- Original interface layout
- Original animation cadence
- Original audio behavior
- Original simulation timing
- Original gameplay behavior

Retain essential platform compatibility fixes, responsive
input and stable presentation.

----------------------------------------------------------
ENHANCED MODE
----------------------------------------------------------

Provide optional improvements:

- High-resolution presentation
- High-refresh-rate presentation
- Widescreen support where validated
- Improved scaling
- Adjustable UI scale
- Optional smooth filtering
- Native hardware cursor
- Improved mouse responsiveness
- Adjustable scrolling
- Modern window management
- Optional autosaves
- Quick save and quick load
- Screenshot support
- Steam Deck controls

Enhanced mode must preserve original simulation behavior.

Users must be able to independently enable or disable
individual enhancements.

Changing presentation profiles must not invalidate
save games.

==========================================================
22. PERFORMANCE OPTIMIZATION
==========================================================

Reference high-end performance target:

CPU: AMD Ryzen 9 5950X
GPU: AMD Radeon RX 7900 XTX
Display: 3840x2160 at 240 Hz
Operating system: CachyOS / Arch Linux
Desktop environment: GNOME Wayland

Detect the available development hardware at runtime.

Do not assume this hardware is present.

Presentation frame budgets:

30 FPS     33.33 ms
60 FPS     16.67 ms
90 FPS     11.11 ms
120 FPS     8.33 ms
144 FPS     6.94 ms
165 FPS     6.06 ms
240 FPS     4.17 ms

Target smooth 4K presentation at 240 Hz on suitable
hardware.

Maintain compatibility with lower-end systems and
integrated GPUs.

Investigate:

- CPU bottlenecks
- GPU bottlenecks
- Texture upload overhead
- Surface conversion overhead
- Redundant framebuffer copies
- Excessive synchronization
- Per-frame allocations
- Repeated resource decoding
- Blocking filesystem operations
- Repeated configuration parsing
- Resource cache efficiency
- Frame pacing
- Idle CPU consumption
- Memory fragmentation

Implement evidence-driven optimizations.

Use appropriate techniques:

- Resource caching
- Texture reuse
- Dirty rectangle updates
- Efficient pixel conversion
- Batched rendering
- Asynchronous loading
- Background decoding
- Reduced synchronization
- Allocation reuse
- Efficient event processing

Keep simulation-sensitive operations deterministic
where the original behavior requires it.

Avoid introducing multithreading into simulation-sensitive
systems without validating behavior.

Collect before-and-after performance measurements.

Report:

- Average FPS
- 1% low FPS
- 0.1% low FPS
- Median frame time
- 95th percentile frame time
- 99th percentile frame time
- CPU utilization
- GPU utilization
- Memory usage
- VRAM usage
- Loading times
- Presentation frequency
- Actual content update frequency

Do not introduce ray tracing, physics engines or expensive
post-processing into this project without a demonstrated
technical requirement.

==========================================================
23. STEAM DECK AND CONTROLLER SUPPORT
==========================================================

Support Steam Deck as a secondary platform.

Target:

- 1280x800 resolution
- 60 Hz and 90 Hz presentation
- Legible interface scaling
- Touchscreen interaction
- Trackpad interaction
- Controller-based cursor
- Configurable button bindings
- On-screen keyboard integration where available
- Suspend and resume
- External display support
- Portable filesystem locations
- Reduced background power consumption

Preserve mouse and keyboard as the primary interaction
model.

Controller support must remain optional and must not
interfere with desktop input behavior.

Validate functionality on actual hardware when available.

Clearly distinguish tested Steam Deck functionality from
untested compatibility expectations.

==========================================================
24. DIAGNOSTICS AND DEVELOPER TOOLS
==========================================================

Implement comprehensive command-line diagnostics.

Support:

--help
--version
--launcher
--skip-launcher
--import-gog
--game-dir
--data-dir
--save-dir
--config-dir
--validate-assets
--verify-installation
--repair-installation
--list-installations
--self-test
--self-test-json
--benchmark
--renderer
--resolution
--display
--windowed
--fullscreen
--borderless
--vsync
--fps-limit
--classic
--enhanced
--language
--debug
--log-level
--diagnostics
--export-diagnostics
--safe-mode

Provide structured logging categories:

- Application
- Installer
- Filesystem
- Compatibility
- Renderer
- Input
- Audio
- Video
- Resources
- Timing
- Simulation
- Save games
- Localization
- Performance

Implement an optional developer overlay displaying:

- FPS
- Frame-time graph
- Presentation frequency
- Simulation frequency
- Input processing time
- Renderer backend
- Framebuffer resolution
- Logical resolution
- Mouse coordinates
- Resource usage
- Texture uploads
- Memory consumption
- Active compatibility options

Ensure diagnostic features can be completely disabled
during ordinary gameplay.

Exclude proprietary content from exported diagnostic
reports.

==========================================================
25. AUTOMATED TESTING AND REGRESSION PREVENTION
==========================================================

Develop automated tests using CTest and an appropriate
C++ testing framework.

Implement tests covering:

INSTALLER

- Installer detection
- Missing BIN files
- Invalid installer selection
- Unsupported installer versions
- Insufficient disk space
- Extraction cancellation
- Interrupted installation recovery
- Duplicate import
- Installation repair
- Reimport without save loss
- Unicode paths
- Paths containing spaces
- Read-only source directories

RESOURCES

- Asset discovery
- Required file validation
- Resource loading
- Invalid resource handling
- Missing resource diagnostics
- Case-insensitive lookup compatibility

RENDERING

- Renderer initialization
- Surface conversion
- Transparency
- Clipping
- Scaling
- Window resizing
- Fullscreen switching
- High-DPI behavior
- Framebuffer presentation
- Renderer fallback

INPUT

- Coordinate conversion
- Mouse click accuracy
- Drag-and-drop
- Keyboard input
- Text entry
- Focus handling
- Edge scrolling
- Multiple monitors

TIMING

- Simulation speed consistency
- Presentation rate independence
- Pause and resume
- Background operation
- Long-frame recovery
- High-refresh-rate behavior

AUDIO

- Initialization
- Playback scheduling
- Looping
- Volume adjustment
- Device switching
- Pause and resume

SAVES

- Original save import
- Save creation
- Save loading
- Round-trip validation
- Backup restoration
- Corrupted save handling
- Persistence across upgrades

STABILITY

- Repeated startup and shutdown
- Repeated game loading
- Repeated menu transitions
- Long-running gameplay
- Missing configuration recovery
- Invalid configuration recovery
- Resource cleanup

Implement screenshot comparison against locally captured
reference images where appropriate.

Use locally supplied original resources for integration
tests.

Use independently created synthetic fixtures for public
CI tests that cannot include proprietary data.

Do not distribute original game assets through CI.

----------------------------------------------------------
SELF-TEST JSON OUTPUT
----------------------------------------------------------

Provide:

./pizza2-native --self-test --self-test-json results.json

Example output structure:

{
  "project": "pizza2-native",
  "version": "0.1.0",
  "platform": "linux-x86_64",
  "installation": {
    "detected": true,
    "source": "gog",
    "validated": true
  },
  "renderer": {
    "backend": "vulkan",
    "initialized": true
  },
  "tests": [
    {
      "name": "installer_detection",
      "status": "PASS",
      "duration_ms": 12
    },
    {
      "name": "campaign_progression",
      "status": "UNVERIFIED",
      "reason": "Extended gameplay validation pending"
    }
  ]
}

Every result must clearly distinguish:

PASS
FAIL
SKIPPED
BLOCKED
UNVERIFIED

Never report success for:

- Unimplemented features
- Placeholder implementations
- Mocked gameplay
- Hardcoded successful results
- Skipped tests
- Unavailable hardware
- Untested functionality
- Compilation alone

Return meaningful process exit codes.

==========================================================
26. BUILD SYSTEM
==========================================================

Use CMake and Ninja.

Support:

- Debug
- Release
- RelWithDebInfo
- AddressSanitizer
- UndefinedBehaviorSanitizer
- ThreadSanitizer where applicable
- Profiling builds

Provide CMake presets.

Example commands:

cmake --preset linux-release

cmake --build --preset linux-release

ctest --preset linux-release \
    --output-on-failure

Provide documented dependency installation scripts for:

- Arch Linux
- CachyOS
- Ubuntu
- Debian
- Fedora

Investigate existing dependency scripts from our
repositories.

Detect available packages before installation.

When a package is unavailable, identify suitable
alternatives and report missing dependencies clearly.

Prefer stable maintained dependencies.

Pin third-party versions when reproducibility requires it.

Avoid unnecessary network access during ordinary builds.

Ensure the application and public test suite can be
compiled without proprietary game assets.

==========================================================
27. APPIMAGE AND DISTRIBUTION
==========================================================

Produce a portable Linux x86-64 AppImage.

The AppImage must contain:

- Native application
- Native launcher
- Supported GOG extraction infrastructure
- Required redistributable runtime dependencies
- Configuration interface
- Installation validation tools
- Desktop integration metadata
- Application icon
- License information
- Third-party notices

The AppImage must never contain:

- Original GOG installer
- Proprietary game executable
- Original game archives
- Proprietary artwork
- Proprietary music
- Original videos
- Original localization resources
- User save games
- Reference memory dumps
- Development Wine prefixes

Test the AppImage in a clean Linux environment.

Verify the complete first-launch workflow:

1. Download or copy the AppImage.
2. Make it executable.
3. Launch the application.
4. Select Import GOG Offline Installer.
5. Select the original setup executable.
6. Detect accompanying installer files.
7. Extract and validate game data.
8. Configure display settings.
9. Launch the game.
10. Save progress.
11. Close the application.
12. Relaunch the AppImage.
13. Load the previous save.
14. Confirm that reimport is unnecessary.

The user must not require:

- Wine
- Proton
- GOG Galaxy
- A Windows installation
- A system-wide innoextract installation
- Manual resource extraction
- Manual configuration file editing

Provide:

- AppImage
- Portable archive where appropriate
- SHA-256 checksums
- Build instructions
- Installation instructions
- Troubleshooting documentation
- Dependency list
- Third-party license documentation

Prepare GitHub Actions workflows for automated builds
and packaging.

Do not publish releases without explicit authorization.

==========================================================
28. DOCUMENTATION AND PROJECT MANAGEMENT
==========================================================

Maintain the following files:

README.md
AGENTS.md
ROADMAP.md
CHANGELOG.md
KNOWN_ISSUES.md
COMPATIBILITY.md
PERFORMANCE.md
TEST_RESULTS.md
CONTRIBUTING.md
THIRD_PARTY_NOTICES.md

Maintain technical documentation:

docs/github-research.md
docs/reusable-components.md
docs/architecture-decisions.md
docs/installer-analysis.md
docs/installation-audit.md
docs/executable-versions.md
docs/dependencies.md
docs/resource-formats.md
docs/compatibility-matrix.md
docs/reference-baseline.md
docs/rendering-analysis.md
docs/timing-analysis.md
docs/input-analysis.md
docs/audio-analysis.md
docs/save-compatibility.md
docs/gog-import.md
docs/building.md
docs/packaging.md
docs/testing.md

Update documentation alongside implementation.

Record evidence supporting compatibility decisions.

Maintain a feature compatibility matrix with:

- Feature
- Original reference behavior
- Current implementation status
- Validation method
- Known deviations
- Remaining work
- Related source files
- Last verified commit

Distinguish implemented features from verified features.

==========================================================
29. DEVELOPMENT MILESTONES
==========================================================

M0 — PROJECT DISCOVERY

- Inspect working directory.
- Retrieve relevant Hindsight memories.
- Investigate GitHub repositories.
- Identify reusable infrastructure.
- Locate supplied GOG installer.
- Establish Git exclusions.

M1 — ORIGINAL INSTALLATION

- Identify installer format.
- Extract supplied GOG installer.
- Inventory original resources.
- Identify executable version.
- Document dependencies.
- Establish reference environment.

M2 — PERMANENT INSTALLER IMPORT

- Implement GOG installer detection.
- Implement extraction infrastructure.
- Implement graphical import wizard.
- Implement installation manifests.
- Implement validation and repair.
- Verify repeated application launches.

M3 — NATIVE PLATFORM FOUNDATION

- Establish C++26 project.
- Implement SDL3 initialization.
- Implement filesystem abstraction.
- Implement configuration management.
- Implement logging and diagnostics.
- Establish native execution architecture.

M4 — GRAPHICS

- Implement required graphics compatibility.
- Implement Vulkan presentation.
- Implement OpenGL fallback.
- Resolve redraw problems.
- Validate original visual output.
- Implement scaling and window management.

M5 — INPUT AND INTERFACE

- Implement SDL3 input translation.
- Resolve mouse delay.
- Resolve keyboard delay.
- Validate menu interaction.
- Validate coordinate transformations.
- Test high-DPI behavior.

M6 — INTERACTIVE GAMEPLAY

- Validate new game initialization.
- Validate city interaction.
- Validate restaurant interaction.
- Validate pizza editor interaction.
- Validate management interfaces.

M7 — SIMULATION AND PERFORMANCE

- Investigate reported 12 FPS limitation.
- Separate presentation and simulation timing.
- Validate game speed behavior.
- Implement frame pacing.
- Profile CPU and GPU usage.
- Validate high-refresh-rate operation.

M8 — AUDIO AND MULTIMEDIA

- Implement native audio compatibility.
- Validate music and sound timing.
- Validate video playback.
- Validate device handling.

M9 — SAVE GAME COMPATIBILITY

- Import original saves.
- Validate save creation.
- Validate save loading.
- Implement backups.
- Verify persistence across upgrades.

M10 — EXTENDED GAMEPLAY VALIDATION

- Validate campaign progression.
- Validate financial behavior.
- Validate employee and customer processing.
- Validate extended gameplay sessions.
- Investigate compatibility discrepancies.

M11 — MODERNIZATION

- Implement widescreen improvements.
- Implement optional UI scaling.
- Implement enhanced input controls.
- Implement quality-of-life features.
- Implement Classic and Enhanced profiles.

M12 — PORTABILITY AND OPTIMIZATION

- Validate Wayland and X11.
- Validate multiple GPU vendors where available.
- Optimize resource loading.
- Optimize presentation.
- Validate Steam Deck compatibility where possible.

M13 — RELEASE PREPARATION

- Build AppImage.
- Validate bundled GOG installer import.
- Test clean installation.
- Test application upgrade.
- Run regression tests.
- Generate checksums.
- Complete documentation.
- Prepare release artifacts.

==========================================================
30. SUBAGENT COORDINATION
==========================================================

Use specialized subagents when supported and beneficial.

Suggested responsibilities:

Agent 1:
GitHub repository investigation and reusable infrastructure.

Agent 2:
GOG installer extraction, permanent import system and
installation validation.

Agent 3:
Legacy graphics compatibility and renderer architecture.

Agent 4:
SDL3 input, window management and high-DPI behavior.

Agent 5:
Simulation timing and performance diagnostics.

Agent 6:
Audio, multimedia and resource compatibility.

Agent 7:
Save game compatibility and filesystem management.

Agent 8:
Automated testing, regression detection and packaging.

The primary agent must coordinate dependencies and ensure
architectural consistency.

Before assigning tasks:

- Define file ownership.
- Define interface contracts.
- Establish shared coding conventions.
- Identify implementation dependencies.
- Prevent conflicting modifications.

Every subagent must provide:

- Files inspected
- Files modified
- Technical findings
- Evidence supporting conclusions
- Tests performed
- Test results
- Remaining limitations
- Recommended next steps

Queue Hindsight retention operations sequentially.

The primary agent must independently review critical
implementations and verify integrated behavior.

Do not accept a subagent's completion claim without
checking its actual changes and test evidence.

==========================================================
31. STRICT DEVELOPMENT AND VERIFICATION RULES
==========================================================

Work autonomously and persistently.

Do not stop after producing:

- Research documents
- Architecture proposals
- Project scaffolding
- Installer extraction
- Empty SDL3 windows
- Resource viewers
- Static screenshots
- Loading screens
- Noninteractive menus
- Compilation success
- Partial compatibility demonstrations

Continue into implementation, compilation, execution,
diagnostics, testing and correction.

Preserve all working functionality.

Do not remove functioning systems to simplify development.

Do not silently disable problematic subsystems.

Do not introduce fake gameplay.

Do not use static screenshots as functioning interfaces.

Do not hardcode successful validation results.

Do not fabricate gameplay behavior.

Do not conceal missing functionality.

Do not introduce undocumented compatibility workarounds.

Do not claim native execution while relying on Wine.

Do not claim full compatibility based on startup alone.

Do not claim correct simulation timing based on visual
appearance alone.

Do not claim 240 FPS gameplay when only an unchanged
framebuffer is being presented repeatedly.

Do not claim successful installer support when extraction
requires undocumented manual intervention.

Do not claim a feature is complete until its actual
behavior has been verified.

When a blocker is encountered:

1. Identify the underlying cause.
2. Gather reproducible evidence.
3. Investigate existing project solutions.
4. Investigate relevant technical documentation.
5. Evaluate alternative implementations.
6. Implement the most appropriate solution.
7. Compile and test.
8. Check for regressions.
9. Document the outcome.
10. Continue development.

When one subsystem is blocked, continue useful independent
work on other subsystems.

Use small, reviewable implementation changes.

Maintain a working build throughout development whenever
possible.

Never commit proprietary resources.

Never destroy original game data or user saves.

==========================================================
32. DEFINITION OF DONE
==========================================================

The project can only be considered release-ready when
the following have been demonstrated:

[ ] Native Linux executable builds successfully.

[ ] Application runs without Wine or Proton.

[ ] Game plays to the end without the original .exe and .dll.

[ ] No original machine code is run or distributed.

[ ] GOG offline installer import works from the GUI.

[ ] Installer extraction works from the AppImage.

[ ] Existing installation directory import works.

[ ] Original game data is validated correctly.

[ ] Original resources remain external to distribution.

[ ] Application remembers imported installation paths.

[ ] Reimport preserves user saves and configuration.

[ ] Installation repair works.

[ ] Main menu is fully interactive.

[ ] New games can be started.

[ ] City interaction works correctly.

[ ] Restaurant management works correctly.

[ ] Pizza editor interaction works correctly.

[ ] Original simulation behavior is preserved.

[ ] High-refresh-rate presentation does not alter game speed.

[ ] Mouse responsiveness issues are resolved.

[ ] Keyboard input works correctly.

[ ] Window resizing works.

[ ] Fullscreen transitions work.

[ ] High-DPI coordinate mapping works.

[ ] Vulkan renderer works.

[ ] OpenGL fallback works.

[ ] Audio playback and event timing are verified.

[ ] Original video playback is verified where applicable.

[ ] Original save import works.

[ ] Saving and loading work reliably.

[ ] Campaign progression has been tested.

[ ] Extended gameplay sessions are stable.

[ ] Classic and Enhanced modes work.

[ ] Automated regression tests pass.

[ ] Known limitations are documented.

[ ] AppImage runs in a clean Linux environment.

[ ] Application upgrades preserve imported game data.

[ ] Distribution contains no proprietary game resources.

Any unverified requirement must remain explicitly marked
as unverified.

==========================================================
33. FINAL EXECUTION DIRECTIVE
==========================================================

Begin immediately.

Follow this initial execution order:

1. Inspect the current working directory.
2. Read existing project instructions.
3. Retrieve available Hindsight memories.
4. Verify GitHub access.
5. Investigate our existing GitHub repositories.
6. Investigate pc2fix and relevant compatibility projects.
7. Locate the supplied GOG installer.
8. Protect proprietary material from Git tracking.
9. Extract the original installation.
10. Inventory the extracted game files.
11. Establish the original reference environment.
12. Measure existing rendering, input and timing problems.
13. Design the native Linux compatibility architecture.
14. Establish the C++26 and SDL3 foundation.
15. Implement permanent GOG installer import.
16. Continue through all development milestones.
17. Compile, execute, validate and iterate.

The ultimate objective is a reliable, maintainable,
modern Linux compatibility project for Pizza Connection 2
that preserves the original game experience and allows
existing owners to continue playing for years to come.

The intended end-user experience is simple:

Download the AppImage.
Launch the application.
Select the original GOG installer.
Import the game.
Play natively on Linux.

Make this workflow a permanent first-class feature of
the project.

Proceed with implementation and verification.
