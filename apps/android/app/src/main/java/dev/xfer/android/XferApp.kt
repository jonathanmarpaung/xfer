package dev.xfer.android

import android.app.Application
import dev.xfer.android.data.SettingsStore
import dev.xfer.android.net.NetworkHelper
import dev.xfer.android.storage.StorageManager

class XferApp : Application() {
  lateinit var settings: SettingsStore
    private set
  lateinit var network: NetworkHelper
    private set
  lateinit var storage: StorageManager
    private set

  override fun onCreate() {
    super.onCreate()
    settings = SettingsStore(this)
    network = NetworkHelper(this)
    storage = StorageManager(this)
  }
}
