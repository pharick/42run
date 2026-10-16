// Placeholder translation unit so the platform library links before a backend exists.
// M0.3 turns this into the stub backend (init() returns false); cmake/backend.cmake
// selects it with -DRUN_PLATFORM=stub or whenever the host backend is not written yet.
namespace platform {}
