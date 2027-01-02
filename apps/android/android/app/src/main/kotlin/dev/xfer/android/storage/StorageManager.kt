package dev.xfer.android.storage

import android.content.ContentValues
import android.content.Context
import android.net.Uri
import android.os.Build
import android.os.Environment
import android.os.StatFs
import android.provider.DocumentsContract
import android.provider.MediaStore
import android.provider.OpenableColumns
import dev.xfer.android.model.SourceItem
import java.io.File
import java.io.FileInputStream
import java.io.FileOutputStream

class StorageManager(private val context: Context) {
  private val cr = context.contentResolver

  fun sanitizeSegment(raw: String): String {
    val cleaned = raw.replace('/', '_').replace('\\', '_').replace('\u0000', '_').trim()
    return when {
      cleaned.isEmpty() || cleaned == "." || cleaned == ".." -> "unnamed"
      else -> cleaned.take(240)
    }
  }

  fun querySingleUri(uri: Uri): SourceItem? {
    if (uri.scheme != "content") return null
    val proj = arrayOf(OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE)
    cr.query(uri, proj, null, null, null)?.use { c ->
      if (!c.moveToFirst()) return null
      val nameIdx = c.getColumnIndex(OpenableColumns.DISPLAY_NAME)
      val sizeIdx = c.getColumnIndex(OpenableColumns.SIZE)
      val name = sanitizeSegment(if (nameIdx >= 0) c.getString(nameIdx) ?: "file" else "file")
      val size = if (sizeIdx >= 0 && !c.isNull(sizeIdx)) c.getLong(sizeIdx) else 0L
      return SourceItem(name, size.coerceAtLeast(0L), 0L, uri, false)
    }
    return null
  }

  fun scanTreeUri(treeUri: Uri): List<SourceItem> {
    if (treeUri.scheme != "content") return emptyList()
    val rootId = DocumentsContract.getTreeDocumentId(treeUri)
    val rootName = sanitizeSegment(rootId.substringAfterLast(':').substringAfterLast('/').ifBlank { "Folder" })
    val out = mutableListOf<SourceItem>()
    out.add(SourceItem(rootName, 0L, 0L, null, true))
    walkTree(treeUri, rootId, rootName, 1, out)
    return out
  }

  private fun walkTree(treeUri: Uri, parentDocId: String, prefix: String, depth: Int, out: MutableList<SourceItem>) {
    if (depth > 128) return
    val childrenUri = DocumentsContract.buildChildDocumentsUriUsingTree(treeUri, parentDocId)
    val proj = arrayOf(
      DocumentsContract.Document.COLUMN_DOCUMENT_ID,
      DocumentsContract.Document.COLUMN_DISPLAY_NAME,
      DocumentsContract.Document.COLUMN_MIME_TYPE,
      DocumentsContract.Document.COLUMN_SIZE,
      DocumentsContract.Document.COLUMN_LAST_MODIFIED,
      DocumentsContract.Document.COLUMN_FLAGS,
    )
    cr.query(childrenUri, proj, null, null, null)?.use { c ->
      while (c.moveToNext()) {
        val docId = c.getString(0) ?: continue
        val name = sanitizeSegment(c.getString(1) ?: "item")
        val mime = c.getString(2) ?: ""
        val size = if (!c.isNull(3)) c.getLong(3) else 0L
        val mtimeNs = if (!c.isNull(4)) c.getLong(4) * 1_000_000L else 0L
        val flags = if (!c.isNull(5)) c.getInt(5) else 0
        if ((flags and DocumentsContract.Document.FLAG_VIRTUAL_DOCUMENT) != 0) continue
        val rel = "$prefix/$name"
        if (mime == DocumentsContract.Document.MIME_TYPE_DIR) {
          out.add(SourceItem(rel, 0L, mtimeNs, null, true))
          walkTree(treeUri, docId, rel, depth + 1, out)
        } else {
          val docUri = DocumentsContract.buildDocumentUriUsingTree(treeUri, docId)
          out.add(SourceItem(rel, size.coerceAtLeast(0L), mtimeNs, docUri, false))
        }
      }
    }
  }

  fun openDetachedFd(uri: Uri?): Int {
    if (uri == null || uri.scheme != "content") return -1
    return runCatching { cr.openFileDescriptor(uri, "r")?.detachFd() ?: -1 }.getOrDefault(-1)
  }

  fun getAvailableInternalBytes(): Long = runCatching {
    StatFs(context.filesDir.path).availableBytes
  }.getOrDefault(0L)

  fun createStagingDir(): File {
    val dir = File(context.filesDir, "xfer_staging/${System.currentTimeMillis()}")
    dir.mkdirs()
    return dir
  }

  fun exportStagingToDownloads(stagingDir: File) {
    if (!stagingDir.exists()) return
    val buf = ByteArray(1024 * 1024)
    stagingDir.walkTopDown().forEach { f ->
      if (!f.isFile || f.absolutePath.contains("/.xfer_sessions/")) return@forEach
      val rel = f.relativeTo(stagingDir).invariantSeparatorsPath
      val parentRel = rel.substringBeforeLast('/', "")
      val fileName = sanitizeSegment(f.name)
      if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
        val sub = if (parentRel.isEmpty()) "Download/XFER" else "Download/XFER/$parentRel"
        val cv = ContentValues().apply {
          put(MediaStore.Downloads.DISPLAY_NAME, fileName)
          put(MediaStore.Downloads.RELATIVE_PATH, sub)
          put(MediaStore.Downloads.IS_PENDING, 1)
        }
        val destUri = cr.insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, cv) ?: return@forEach
        cr.openOutputStream(destUri)?.use { os ->
          FileInputStream(f).use { ins ->
            while (true) {
              val n = ins.read(buf)
              if (n <= 0) break
              os.write(buf, 0, n)
            }
          }
        }
        cv.clear()
        cv.put(MediaStore.Downloads.IS_PENDING, 0)
        cr.update(destUri, cv, null, null)
      } else {
        @Suppress("DEPRECATION")
        val root = File(Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS), "XFER")
        val target = if (parentRel.isEmpty()) File(root, fileName) else File(File(root, parentRel), fileName)
        target.parentFile?.mkdirs()
        FileInputStream(f).use { ins ->
          FileOutputStream(target).use { os ->
            while (true) {
              val n = ins.read(buf)
              if (n <= 0) break
              os.write(buf, 0, n)
            }
          }
        }
      }
      f.delete()
    }
    stagingDir.deleteRecursively()
  }

  fun copyUriToTemp(uri: Uri, nameHint: String): File? {
    if (uri.scheme != "content") return null
    val tmp = File(context.cacheDir, "vault_${System.currentTimeMillis()}_${sanitizeSegment(nameHint)}")
    return runCatching {
      cr.openInputStream(uri)?.use { ins ->
        FileOutputStream(tmp).use { os -> ins.copyTo(os, 256 * 1024) }
      }
      tmp
    }.getOrNull()
  }
}
