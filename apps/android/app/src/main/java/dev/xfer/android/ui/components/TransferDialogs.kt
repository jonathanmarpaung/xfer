package dev.xfer.android.ui.components

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.window.DialogProperties
import dev.xfer.android.model.TransferState
import dev.xfer.android.model.stateName

@Composable
fun SasDialog(code: String, onAccept: () -> Unit, onReject: () -> Unit) {
  val formatted = if (code.length == 6) "${code.substring(0, 3)} ${code.substring(3)}" else code
  AlertDialog(
    onDismissRequest = {},
    properties = DialogProperties(dismissOnBackPress = false, dismissOnClickOutside = false),
    title = { Text("Verify Pairing Code") },
    text = {
      Column(horizontalAlignment = Alignment.CenterHorizontally, modifier = Modifier.fillMaxWidth()) {
        Text("Confirm this 6-digit code matches on both screens.")
        Spacer(Modifier.height(16.dp))
        Text(formatted, fontSize = 36.sp, fontWeight = FontWeight.Bold, letterSpacing = 6.sp)
      }
    },
    confirmButton = { Button(onClick = onAccept) { Text("Match & Continue") } },
    dismissButton = { OutlinedButton(onClick = onReject) { Text("Reject") } },
  )
}

@Composable
fun TransferDialog(
  state: TransferState,
  samples: List<Long>,
  onPauseResume: () -> Unit,
  onCancel: () -> Unit,
) {
  val bytePct = if (state.totalBytes > 0L) (state.diskBytesDone.toFloat() / state.totalBytes).coerceIn(0f, 1f) else 0f
  val filePct = if (state.totalFiles > 0) (state.filesDone.toFloat() / state.totalFiles).coerceIn(0f, 1f) else 0f
  AlertDialog(
    onDismissRequest = {},
    properties = DialogProperties(dismissOnBackPress = false, dismissOnClickOutside = false),
    title = { Text(if (state.isExporting) "Exporting to Downloads/XFER..." else stateName(state.stateCode)) },
    text = {
      Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
        LinearProgressIndicator(progress = { bytePct }, modifier = Modifier.fillMaxWidth())
        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
          Text("${formatBytes(state.diskBytesDone)} / ${formatBytes(state.totalBytes)}", style = MaterialTheme.typography.bodySmall)
          Text("${formatBytes(state.netBps)}/s", style = MaterialTheme.typography.bodySmall)
        }
        LinearProgressIndicator(progress = { filePct }, modifier = Modifier.fillMaxWidth(), color = Color(0xFF16A34A))
        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
          Text("${state.filesDone} / ${state.totalFiles} files", style = MaterialTheme.typography.bodySmall)
          Text("ETA ${formatEta(state.etaSeconds)}", style = MaterialTheme.typography.bodySmall)
        }
        if (samples.size >= 2) {
          Canvas(Modifier.fillMaxWidth().height(72.dp)) {
            val mx = (samples.maxOrNull() ?: 1L).coerceAtLeast(1L).toFloat()
            val path = Path()
            samples.forEachIndexed { i, v ->
              val x = (i.toFloat() / (samples.size - 1)) * size.width
              val y = size.height - (v / mx) * (size.height - 8f) - 4f
              if (i == 0) path.moveTo(x, y) else path.lineTo(x, y)
            }
            drawPath(path, Color(0xFF2563EB), style = Stroke(width = 4f))
            drawLine(Color.Gray.copy(alpha = 0.25f), Offset(0f, size.height), Offset(size.width, size.height))
          }
        }
      }
    },
    confirmButton = { OutlinedButton(onClick = onPauseResume) { Text(if (state.isPaused) "Resume" else "Pause") } },
    dismissButton = { Button(onClick = onCancel) { Text("Cancel") } },
  )
}
