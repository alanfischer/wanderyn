// A line someone says, as rows of text at the bottom of the screen: wrapped, and paged through as
// its recording plays.
#pragma once
#include <stdint.h>
#include <string.h>

namespace caption {

constexpr int cols = 29, max_rows = 3;
using rows = char[max_rows][cols + 1];

// The rows of said to show, at most rows_max (1 to max_rows) of them, gone_ms into a recording of
// whole_ms, into out. Returns how many.
inline int page(const char * said, int rows_max, uint32_t gone_ms, uint32_t whole_ms, rows & out) {
	// Where each row starts and how long it is, breaking at the last space that fits.
	constexpr int most = 12;
	const char * start[most];
	int len[most], n = 0;
	for (const char * c = said; *c && n < most; n++) {
		int l = static_cast<int>(strlen(c));
		if (l > cols) {
			l = cols;
			while (l > 0 && c[l] != ' ')
				l--;
			if (l == 0)
				l = cols;
		}
		start[n] = c;
		len[n] = l;
		for (c += l; *c == ' ';)
			c++;
	}
	const int pages = (n + rows_max - 1) / rows_max;
	int page = static_cast<int>(uint64_t(gone_ms) * pages / (whole_ms ? whole_ms : 1));
	page = page < pages ? page : pages - 1;
	int shown = 0;
	for (int r = page * rows_max; r < n && shown < rows_max; r++, shown++) {
		memcpy(out[shown], start[r], static_cast<size_t>(len[r]));
		out[shown][len[r]] = 0;
	}
	return shown;
}

} // namespace caption
