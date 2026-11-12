#pragma once

#include <QSqlDatabase>
#include <QString>
#include <QStringList>

namespace pulse::library {

/// Gives the history of a track whose file has gone to the file that took its place, when the file
/// was moved or renamed.
///
/// A scan flags a vanished file `missing` and adds the file that appeared elsewhere as a new row:
/// without this the moved track would start again at zero plays and the old row would sit in the
/// *Missing* view for ever. A missing track and a live one are taken to be the same file when they
/// have the same size, the same length and the same title, artist and album — and only when the
/// pairing is unambiguous (exactly one of each) and the live one has never been played, so that
/// nothing already counted is overwritten. The live row then takes the missing one's play count,
/// last play, `added_at` and `play_history`, and the missing row is deleted. One transaction.
///
/// Returns how many tracks were joined with their old rows. Cheap when nothing is missing (one
/// query); otherwise it reads the tracks that were never played once.
int adoptMovedFiles(QSqlDatabase db);

/// Deletes the tracks of @p paths that are flagged `missing` (with their play history); a track
/// that is not missing is never touched, whatever the path. Returns how many rows were deleted.
/// One transaction; -1 when the database refuses.
int forgetMissingTracks(QSqlDatabase db, const QStringList& paths);

} // namespace pulse::library
