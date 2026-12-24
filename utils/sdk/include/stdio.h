#ifndef CC2_STDIO_H
#define CC2_STDIO_H

/*
 * CC2 has no standard stdin/stdout or hosted file streams yet. Keep this
 * guard header so z88dk's CP/M stdio declarations are not picked up instead.
 * Use <cc2/video.h> for screen output and <cc2/input.h> for matrix input.
 */
#error "CC2 stdio is not implemented; use the CC2 video and input APIs"

#endif
