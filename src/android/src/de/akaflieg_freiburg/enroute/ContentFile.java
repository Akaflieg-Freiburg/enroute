/***************************************************************************
 *   Copyright (C) 2026 by Stefan Kebekus                                  *
 *   stefan.kebekus@gmail.com                                              *
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 3 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 *   This program is distributed in the hope that it will be useful,       *
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of        *
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         *
 *   GNU General Public License for more details.                          *
 *                                                                         *
 *   You should have received a copy of the GNU General Public License     *
 *   along with this program; if not, write to the                         *
 *   Free Software Foundation, Inc.,                                       *
 *   59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.             *
 ***************************************************************************/

package de.akaflieg_freiburg.enroute;

import android.content.Context;
import android.database.Cursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.DocumentsContract;
import android.provider.OpenableColumns;
import android.util.Log;

import java.io.IOException;
import java.io.OutputStream;

/**
 * Access to files behind content:// URIs, called from C++.
 *
 * The URIs are passed on exactly as Android delivered them. QFile is unsuitable, because Qt decodes
 * and re-encodes the URI. Android grants permissions for one exact URI, so access is denied if the
 * encoding differs. This happens for file names that contain one of the characters ()!'*, see
 * https://github.com/Akaflieg-Freiburg/enroute/issues/713
 */
public class ContentFile {

  private static final String TAG = "ContentFile";

  /**
   * Open a document for reading.
   *
   * @param context the application context.
   *
   * @param uriString content URI of the document.
   *
   * @return A file descriptor that the caller must close, or -1 on error.
   */
  public static int openForReading(Context context, String uriString) {
    try {
      ParcelFileDescriptor descriptor =
          context.getContentResolver().openFileDescriptor(Uri.parse(uriString), "r");
      return (descriptor != null) ? descriptor.detachFd() : -1;
    } catch (Exception e) {
      Log.w(TAG, "openForReading() failed: " + e);
      return -1;
    }
  }

  /**
   * Replace the content of a document.
   *
   * On failure, this method removes the document if it is incomplete or empty. The 'create document'
   * dialog creates an empty document, which must not be left behind.
   *
   * @param context the application context.
   *
   * @param uriString content URI of the document.
   *
   * @param data new content of the document.
   *
   * @return True on success.
   */
  public static boolean write(Context context, String uriString, byte[] data) {
    Uri uri = Uri.parse(uriString);
    boolean opened = false;

    // Mode "wt" truncates the document, in case the user chose to overwrite a longer one. Some
    // document providers report errors only when the stream is closed.
    try (OutputStream stream = context.getContentResolver().openOutputStream(uri, "wt")) {
      if (stream == null) {
        throw new IOException("no output stream");
      }
      opened = true;
      stream.write(data);
      stream.flush();
    } catch (Exception e) {
      Log.w(TAG, "write() failed: " + e);
      // If the document could not be opened, then it might be an existing document whose content is
      // still intact.
      if (opened || isEmpty(context, uri)) {
        delete(context, uri);
      }
      return false;
    }
    return true;
  }

  /**
   * Append a suffix to the name of a document, unless the name already ends with it.
   *
   * Call this method only after the content has been written. The URI may become invalid, and on
   * Android 9 renameDocument() renames the document, but then throws an exception instead of
   * returning the new URI. Failure is not an error: at worst, the document keeps its name.
   *
   * @param context the application context.
   *
   * @param uriString content URI of the document.
   *
   * @param suffix file name suffix, without the leading dot.
   */
  public static void appendSuffix(Context context, String uriString, String suffix) {
    Uri uri = Uri.parse(uriString);
    String name = displayName(context, uri);
    String dotSuffix = "." + suffix;
    if (name == null
        || name.regionMatches(
            true, name.length() - dotSuffix.length(), dotSuffix, 0, dotSuffix.length())) {
      return;
    }

    // If the new name is taken, the provider for local folders chooses a similar one. That for the
    // folder 'Downloads' throws an IllegalStateException instead, so add a number here. The limit is
    // the one that Android itself uses.
    for (int i = 0; i <= 32; i++) {
      String newName = name + ((i == 0) ? "" : " (" + i + ")") + dotSuffix;
      try {
        DocumentsContract.renameDocument(context.getContentResolver(), uri, newName);
        return;
      } catch (IllegalStateException e) {
        Log.w(TAG, "Unable to rename document, trying another name: " + e);
      } catch (Exception e) {
        Log.w(TAG, "Unable to rename document: " + e);
        return;
      }
    }
  }

  /** Returns the file name of the document, or null if the name is not known. */
  private static String displayName(Context context, Uri uri) {
    String[] projection = {OpenableColumns.DISPLAY_NAME};
    try (Cursor cursor = context.getContentResolver().query(uri, projection, null, null, null)) {
      return (cursor != null && cursor.moveToFirst()) ? cursor.getString(0) : null;
    } catch (Exception e) {
      return null;
    }
  }

  /** Returns true only if the document is known to have size zero. */
  private static boolean isEmpty(Context context, Uri uri) {
    String[] projection = {OpenableColumns.SIZE};
    try (Cursor cursor = context.getContentResolver().query(uri, projection, null, null, null)) {
      return cursor != null
          && cursor.moveToFirst()
          && !cursor.isNull(0)
          && cursor.getLong(0) == 0;
    } catch (Exception e) {
      return false;
    }
  }

  private static void delete(Context context, Uri uri) {
    try {
      DocumentsContract.deleteDocument(context.getContentResolver(), uri);
    } catch (Exception e) {
      Log.w(TAG, "Unable to remove document: " + e);
    }
  }
}
