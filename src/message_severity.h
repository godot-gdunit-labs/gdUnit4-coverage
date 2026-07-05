// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text
//
// Severity of the user-facing messages the runner and the downloader emit.

#ifndef GDUNIT4_COVERAGE_MESSAGE_SEVERITY_H
#define GDUNIT4_COVERAGE_MESSAGE_SEVERITY_H

namespace gdunit4_coverage {

// The values match EditorToaster::Severity, so the editor layer forwards them
// to the toaster 1:1.
enum MessageSeverity {
	MESSAGE_INFO = 0,
	MESSAGE_WARNING = 1,
	MESSAGE_ERROR = 2,
};

} // namespace gdunit4_coverage

#endif // GDUNIT4_COVERAGE_MESSAGE_SEVERITY_H
