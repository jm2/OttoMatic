// Altered for Otto Matic from SDL 3.4.12's android-project copy: GATT operations that fail to
// start are retried, setup reconnects when a request never calls back, setup steps check their
// GATT status, superseded GATT clients are closed and their callbacks ignored, a Triton
// controller registers only once, and feature and Triton output reports keep their last byte.
// See THIRD-PARTY-LICENSES.md.
package org.libsdl.app;

import android.content.Context;
import android.bluetooth.BluetoothDevice;
import android.bluetooth.BluetoothGatt;
import android.bluetooth.BluetoothGattCallback;
import android.bluetooth.BluetoothGattCharacteristic;
import android.bluetooth.BluetoothGattDescriptor;
import android.bluetooth.BluetoothManager;
import android.bluetooth.BluetoothProfile;
import android.bluetooth.BluetoothGattService;
import android.hardware.usb.UsbDevice;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.os.*;

//import com.android.internal.util.HexDump;

import java.lang.Runnable;
import java.util.Arrays;
import java.util.HashMap;
import java.util.LinkedList;
import java.util.UUID;

import java.util.regex.Pattern;
import java.util.regex.Matcher;

class HIDDeviceBLESteamController extends BluetoothGattCallback implements HIDDevice {

    private static final String TAG = "hidapi";
    private HIDDeviceManager mManager;
    private BluetoothDevice mDevice;
    private int mDeviceId;
    // Replaced from Binder callback threads, so read it fresh everywhere.
    private volatile BluetoothGatt mGatt;
    // Set from Binder callback threads and read on the main thread. Only claimRegistration()
    // sets it and shutdown() clears it, both under mClientLock.
    private volatile boolean mIsRegistered = false;
    // Held while the GATT client is replaced, and wherever setup state or the operation queue
    // changes for a client, so a late callback from a replaced client can't change its
    // replacement's state. Always taken before mOperations, never after.
    private final Object mClientLock = new Object();
    private boolean mIsConnected = false;
    private boolean mIsChromebook = false;
    private boolean mIsReconnecting = false;
    // Set from Binder callback threads, under mClientLock, and read on the main thread.
    private volatile boolean mHasEnabledNotifications = false;
    private volatile boolean mHasSeenInputUpdate = false;
    private boolean mFrozen = false;
    private LinkedList<GattOperation> mOperations;
    GattOperation mCurrentOperation = null;
    private Handler mHandler;
    private int mProductId = -1;
    private int mReportId = 0;
    private UUID mInputCharacteristic;
    private int mValveModeFailures = 0;
    private int mSetupStallReconnects = 0;

    private static final int D0G_BLE2_PID = 0x1106;
    private static final int TRITON_BLE_PID = 0x1303;


    private static final int TRANSPORT_AUTO = 0;
    private static final int TRANSPORT_BREDR = 1;
    private static final int TRANSPORT_LE = 2;

    private static final int CHROMEBOOK_CONNECTION_CHECK_INTERVAL = 10000;

    // Android refuses to start a GATT operation while another is in flight (an MTU request, for
    // example), so an operation that fails to start is tried again a few times before it's dropped.
    private static final int GATT_OPERATION_MAX_ATTEMPTS = 3;
    private static final int GATT_OPERATION_RETRY_DELAY_MS = 100;
    private static final int VALVE_MODE_MAX_ATTEMPTS = 3;

    // Android allows one request at a time on a GATT client and refuses any other until the
    // outstanding one calls back, so a setup request that never calls back would block setup
    // until the connection changes. If one is still waiting after this long, the client is
    // replaced and setup starts again, at most this many times for a controller.
    private static final int SETUP_GATT_OPERATION_TIMEOUT_MS = 5000;
    private static final int SETUP_STALL_MAX_RECONNECTS = 2;

    static final UUID steamControllerService = UUID.fromString("100F6C32-1735-4313-B402-38567131E5F3");
    static final UUID inputCharacteristicD0G = UUID.fromString("100F6C33-1735-4313-B402-38567131E5F3");
    static final UUID inputCharacteristicTriton_0x45 = UUID.fromString("100F6C7A-1735-4313-B402-38567131E5F3");
    static final UUID inputCharacteristicTriton_0x47 = UUID.fromString("100F6C7C-1735-4313-B402-38567131E5F3");
    static final UUID reportCharacteristic = UUID.fromString("100F6C34-1735-4313-B402-38567131E5F3");
    static final Pattern reportCharacteristicPattern = Pattern.compile("100F6C([0-9A-Z]{2})", Pattern.CASE_INSENSITIVE);
    static private final byte[] enterValveMode = new byte[] { (byte)0xC0, (byte)0x87, 0x03, 0x08, 0x07, 0x00 };

    private HashMap<Integer, BluetoothGattCharacteristic> mOutputReportChars = new HashMap<Integer, BluetoothGattCharacteristic>();

    static class GattOperation {
        private enum Operation {
            CHR_READ,
            CHR_WRITE,
            ENABLE_NOTIFICATION
        }

        Operation mOp;
        UUID mUuid;
        byte[] mValue;
        BluetoothGatt mGatt;
        int mDelayMs = 0;
        int mAttempts = 0;
        boolean mStarted = false; // guarded by mOperations

        private GattOperation(BluetoothGatt gatt, GattOperation.Operation operation, UUID uuid) {
            mGatt = gatt;
            mOp = operation;
            mUuid = uuid;
        }

        private GattOperation(BluetoothGatt gatt, GattOperation.Operation operation, UUID uuid, int delayMs) {
            mGatt = gatt;
            mOp = operation;
            mUuid = uuid;
            mDelayMs = delayMs;
        }

        private GattOperation(BluetoothGatt gatt, GattOperation.Operation operation, UUID uuid, byte[] value) {
            mGatt = gatt;
            mOp = operation;
            mUuid = uuid;
            mValue = value;
        }

        private GattOperation(BluetoothGatt gatt, GattOperation.Operation operation, UUID uuid, byte[] value, int delayMs) {
            mGatt = gatt;
            mOp = operation;
            mUuid = uuid;
            mValue = value;
            mDelayMs = delayMs;
        }

        // Starts the operation. Returns true if Android accepted it, so a GATT callback will
        // follow; false if it was refused or could not be issued, so no callback will come.
        public boolean run() {
            // This is executed in main thread
            BluetoothGattCharacteristic chr = getCharacteristic(mUuid);
            if (chr == null) {
                Log.e(TAG, "Missing characteristic " + mUuid.toString());
                return false;
            }

            switch (mOp) {
                case CHR_READ:
                    //Log.v(TAG, "Reading characteristic " + chr.getUuid());
                    if (!mGatt.readCharacteristic(chr)) {
                        Log.e(TAG, "Unable to read characteristic " + mUuid.toString());
                        return false;
                    }
                    return true;
                case CHR_WRITE:
                    //Log.v(TAG, "Writing characteristic " + chr.getUuid() + " value=" + HexDump.toHexString(value));
                    chr.setValue(mValue);
                    if (!mGatt.writeCharacteristic(chr)) {
                        Log.e(TAG, "Unable to write characteristic " + mUuid.toString());
                        return false;
                    }
                    return true;
                case ENABLE_NOTIFICATION:
                    //Log.v(TAG, "Writing descriptor of " + chr.getUuid());
                    BluetoothGattDescriptor cccd = chr.getDescriptor(UUID.fromString("00002902-0000-1000-8000-00805f9b34fb"));
                    if (cccd == null) {
                        Log.e(TAG, "Missing notification descriptor on " + mUuid.toString());
                        return false;
                    }
                    int properties = chr.getProperties();
                    byte[] value;
                    if ((properties & BluetoothGattCharacteristic.PROPERTY_NOTIFY) == BluetoothGattCharacteristic.PROPERTY_NOTIFY) {
                        value = BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE;
                    } else if ((properties & BluetoothGattCharacteristic.PROPERTY_INDICATE) == BluetoothGattCharacteristic.PROPERTY_INDICATE) {
                        value = BluetoothGattDescriptor.ENABLE_INDICATION_VALUE;
                    } else {
                        Log.e(TAG, "Unable to start notifications on input characteristic");
                        return false;
                    }

                    mGatt.setCharacteristicNotification(chr, true);
                    cccd.setValue(value);
                    if (!mGatt.writeDescriptor(cccd)) {
                        Log.e(TAG, "Unable to write descriptor " + mUuid.toString());
                        return false;
                    }
                    return true;
            }
            return false;
        }

        // Whether a GATT callback of this kind, for this characteristic, answers this operation.
        boolean matches(BluetoothGatt gatt, Operation op, UUID uuid) {
            return mGatt == gatt && mOp == op && mUuid.equals(uuid);
        }

        public int getDelayMs() { return mDelayMs; }

        private BluetoothGattCharacteristic getCharacteristic(UUID uuid) {
            if (mGatt == null) {
                return null; // queued after shutdown
            }
            BluetoothGattService valveService = mGatt.getService(steamControllerService);
            if (valveService == null)
                return null;
            return valveService.getCharacteristic(uuid);
        }

        static public GattOperation readCharacteristic(BluetoothGatt gatt, UUID uuid) {
            return new GattOperation(gatt, Operation.CHR_READ, uuid);
        }

        static public GattOperation writeCharacteristic(BluetoothGatt gatt, UUID uuid, byte[] value) {
            return new GattOperation(gatt, Operation.CHR_WRITE, uuid, value);
        }

        static public GattOperation enableNotification(BluetoothGatt gatt, UUID uuid) {
            return new GattOperation(gatt, Operation.ENABLE_NOTIFICATION, uuid);
        }

        static public GattOperation enableNotification(BluetoothGatt gatt, UUID uuid, int delayMs) {
            return new GattOperation(gatt, Operation.ENABLE_NOTIFICATION, uuid, delayMs);
        }
    }

    HIDDeviceBLESteamController(HIDDeviceManager manager, BluetoothDevice device) {
        mManager = manager;
        mDevice = device;
        mDeviceId = mManager.getDeviceIDForIdentifier(getIdentifier());
        mIsRegistered = false;
        mIsChromebook = SDLActivity.isChromebook();
        mOperations = new LinkedList<GattOperation>();
        mHandler = new Handler(Looper.getMainLooper());

        // Stored under the client lock, like a replacement, so isCurrentGatt() can't see the
        // client's first callbacks before the client itself.
        synchronized (mClientLock) {
            mHasEnabledNotifications = false;
            mHasSeenInputUpdate = false;
            mGatt = connectGatt();
        }
        // final HIDDeviceBLESteamController finalThis = this;
        // mHandler.postDelayed(new Runnable() {
        //     @Override
        //     void run() {
        //         finalThis.checkConnectionForChromebookIssue();
        //     }
        // }, CHROMEBOOK_CONNECTION_CHECK_INTERVAL);
    }

    String getIdentifier() {
        return String.format("SteamController.%s", mDevice.getAddress());
    }

    BluetoothGatt getGatt() {
        return mGatt;
    }

    // Because on Chromebooks we show up as a dual-mode device, it will attempt to connect TRANSPORT_AUTO, which will use TRANSPORT_BREDR instead
    // of TRANSPORT_LE.  Let's force ourselves to connect low energy.
    private BluetoothGatt connectGatt(boolean managed) {
        if (Build.VERSION.SDK_INT >= 23 /* Android 6.0 (M) */) {
            try {
                return mDevice.connectGatt(mManager.getContext(), managed, this, TRANSPORT_LE);
            } catch (Exception e) {
                return mDevice.connectGatt(mManager.getContext(), managed, this);
            }
        } else {
            return mDevice.connectGatt(mManager.getContext(), managed, this);
        }
    }

    private BluetoothGatt connectGatt() {
        return connectGatt(false);
    }

    protected int getConnectionState() {

        Context context = mManager.getContext();
        if (context == null) {
            // We are lacking any context to get our Bluetooth information.  We'll just assume disconnected.
            return BluetoothProfile.STATE_DISCONNECTED;
        }

        BluetoothManager btManager = (BluetoothManager)context.getSystemService(Context.BLUETOOTH_SERVICE);
        if (btManager == null) {
            // This device doesn't support Bluetooth.  We should never be here, because how did
            // we instantiate a device to start with?
            return BluetoothProfile.STATE_DISCONNECTED;
        }

        return btManager.getConnectionState(mDevice, BluetoothProfile.GATT);
    }

    // Swaps in a fresh GATT client. The old one is closed as well as disconnected, or every
    // recovery attempt would leak a client; closing also stops its callbacks, and any already on
    // their way are dropped by isCurrentGatt(). Operations queued for the old client can't
    // complete on it, so setup starts again from scratch on the new one.
    private void replaceGattClient() {
        synchronized (mClientLock) {
            if (mManager == null) {
                // Shut down, possibly while a callback that wanted a new client was on its way
                return;
            }
            BluetoothGatt old = mGatt;
            if (old != null) {
                closeGattClient(old);
            }
            synchronized (mOperations) {
                mCurrentOperation = null;
                mOperations.clear();
            }
            mHasEnabledNotifications = false;
            mHasSeenInputUpdate = false;
            mValveModeFailures = 0;
            mGatt = connectGatt(false);
        }
    }

    private static void closeGattClient(BluetoothGatt gatt) {
        gatt.disconnect();
        gatt.close();
    }

    // False for callbacks from a client that has been replaced or shut down. It takes the lock
    // that creating and replacing a client hold until the new client is stored: a new client's
    // first callback can arrive on a Binder thread before connectGatt() returns, and without
    // the lock it would be taken for a replaced client's and dropped. Callbacks don't hold
    // mOperations when they call this, so the lock order holds.
    private boolean isCurrentGatt(BluetoothGatt gatt) {
        synchronized (mClientLock) {
            return gatt != null && gatt == mGatt;
        }
    }

    void reconnect() {

        if (getConnectionState() != BluetoothProfile.STATE_CONNECTED) {
            replaceGattClient();
        }

    }

    protected void checkConnectionForChromebookIssue() {
        if (!mIsChromebook) {
            // We only do this on Chromebooks, because otherwise it's really annoying to just attempt
            // over and over.
            return;
        }

        int connectionState = getConnectionState();

        switch (connectionState) {
            case BluetoothProfile.STATE_CONNECTED:
                if (!mIsConnected) {
                    // We are in the Bad Chromebook Place.  We can force a disconnect
                    // to try to recover.
                    Log.v(TAG, "Chromebook: We are in a very bad state; the controller shows as connected in the underlying Bluetooth layer, but we never received a callback.  Forcing a reconnect.");
                    mIsReconnecting = true;
                    replaceGattClient();
                    break;
                }
                else if (!isRegistered()) {
                    if (mGatt.getServices().size() > 0) {
                        Log.v(TAG, "Chromebook: We are connected to a controller, but never got our registration.  Trying to recover.");
                        probeService(mGatt);
                    }
                    else {
                        Log.v(TAG, "Chromebook: We are connected to a controller, but never discovered services.  Trying to recover.");
                        mIsReconnecting = true;
                        replaceGattClient();
                        break;
                    }
                }
                else {
                    Log.v(TAG, "Chromebook: We are connected, and registered.  Everything's good!");
                    return;
                }
                break;

            case BluetoothProfile.STATE_DISCONNECTED:
                Log.v(TAG, "Chromebook: We have either been disconnected, or the Chromebook BtGatt.ContextMap bug has bitten us.  Attempting a disconnect/reconnect, but we may not be able to recover.");

                mIsReconnecting = true;
                replaceGattClient();
                break;

            case BluetoothProfile.STATE_CONNECTING:
                Log.v(TAG, "Chromebook: We're still trying to connect.  Waiting a bit longer.");
                break;
        }

        final HIDDeviceBLESteamController finalThis = this;
        mHandler.postDelayed(new Runnable() {
            @Override
            public void run() {
                finalThis.checkConnectionForChromebookIssue();
            }
        }, CHROMEBOOK_CONNECTION_CHECK_INTERVAL);
    }

    private boolean isRegistered() {
        return mIsRegistered;
    }

    // Records that notifications are on, unless gatt has been replaced: its replacement has to
    // enable them again.
    // Records that input has arrived, unless gatt has been replaced: the replacement's delayed
    // notification check must not take a replaced client's input as its own.
    private boolean markInputSeen(BluetoothGatt gatt) {
        synchronized (mClientLock) {
            if (gatt == null || gatt != mGatt) {
                return false;
            }
            mHasSeenInputUpdate = true;
            return true;
        }
    }

    private boolean markNotificationsEnabled(BluetoothGatt gatt) {
        synchronized (mClientLock) {
            if (gatt == null || gatt != mGatt) {
                return false;
            }
            mHasEnabledNotifications = true;
            return true;
        }
    }

    // Counts a failed Valve-mode write on gatt and returns the count, or -1 if gatt has been
    // replaced: the count belongs to the replacement then.
    private int countValveModeFailure(BluetoothGatt gatt) {
        synchronized (mClientLock) {
            if (gatt == null || gatt != mGatt) {
                return -1;
            }
            return ++mValveModeFailures;
        }
    }

    // Marks the controller registered for the client that finished setting it up, unless that
    // client has been replaced or the controller shut down. It takes the lock the replacement
    // and shutdown hold, so a registration can't survive the replacement of the client that
    // produced it. Returns the manager to report the controller to, or null if not claimed.
    private HIDDeviceManager claimRegistration(BluetoothGatt gatt) {
        synchronized (mClientLock) {
            if (mIsRegistered || mManager == null || gatt == null || gatt != mGatt) {
                return null;
            }
            mIsRegistered = true;
            return mManager;
        }
    }

    // Sets up the controller on gatt, the client whose services were discovered. Its operations
    // are queued for gatt, so they're dropped if gatt has been replaced in the meantime.
    private boolean probeService(BluetoothGatt gatt) {

        if (isRegistered()) {
            return true;
        }

        if (!mIsConnected) {
            return false;
        }

        if (gatt == null) {
            return false;
        }

        Log.v(TAG, "probeService controller=" + this);

        for (BluetoothGattService service : gatt.getServices()) {
            if (service.getUuid().equals(steamControllerService)) {
                Log.v(TAG, "Found Valve steam controller service " + service.getUuid());

                for (BluetoothGattCharacteristic chr : service.getCharacteristics()) {
                    if (chr.getUuid().equals(inputCharacteristicTriton_0x45)) {
                        Log.v(TAG, "Found Triton input characteristic 0x45");
                        mProductId = TRITON_BLE_PID;
                        mReportId = 0x45;
                        mInputCharacteristic = chr.getUuid();
                    } else if (chr.getUuid().equals(inputCharacteristicTriton_0x47)) {
                        Log.v(TAG, "Found Triton input characteristic 0x47");
                        mProductId = TRITON_BLE_PID;
                        mReportId = 0x47;
                        mInputCharacteristic = chr.getUuid();
                    } else if (chr.getUuid().equals(inputCharacteristicD0G)) {
                        Log.v(TAG, "Found D0G input characteristic");
                        mProductId = D0G_BLE2_PID;
                        mReportId = 0x03;
                        mInputCharacteristic = chr.getUuid();
                    } else {
                        Matcher matcher = reportCharacteristicPattern.matcher(chr.getUuid().toString());

                        if (matcher.find()) {
                            try {
                                int reportId = Integer.parseInt(matcher.group(1), 16);

                                reportId -= 0x35;
                                if (reportId >= 0x80) {
                                    // This is a Triton output report characteristic that we need to care about.
                                    Log.v(TAG, "Found Triton output report 0x" + Integer.toString(reportId, 16));
                                    mOutputReportChars.put(reportId, chr);
                                }
                            }
                            catch (NumberFormatException nfe) {
                                Log.w(TAG, "Could not parse report characteristic " + chr.getUuid().toString() + ": " + nfe.toString());
                            }
                        }
                    }
                }

                for (BluetoothGattCharacteristic chr : service.getCharacteristics()) {
                    if (chr.getUuid().equals(mInputCharacteristic)) {
                        // Start notifications
                        BluetoothGattDescriptor cccd = chr.getDescriptor(UUID.fromString("00002902-0000-1000-8000-00805f9b34fb"));
                        if (cccd != null) {
                            enableNotification(gatt, chr.getUuid());
                        }
                    }
                }
                return true;
            }
        }

        if ((gatt.getServices().size() == 0) && mIsChromebook && !mIsReconnecting) {
            Log.e(TAG, "Chromebook: Discovered services were empty; this almost certainly means the BtGatt.ContextMap bug has bitten us.");
            mIsConnected = false;
            mIsReconnecting = true;
            replaceGattClient();
        }

        return false;
    }

    //////////////////////////////////////////////////////////////////////////////////////////////////////
    //////////////////////////////////////////////////////////////////////////////////////////////////////
    //////////////////////////////////////////////////////////////////////////////////////////////////////

    // Called from a GATT callback. Only completes the current operation if the callback answers
    // it. Android allows one request at a time on a GATT client and refuses any other until the
    // outstanding one calls back, so a started operation stays current until its callback. The
    // client must match too: a late callback from a replaced client mustn't complete an
    // operation of its replacement on the same characteristic.
    private void finishCurrentGattOperation(BluetoothGatt gatt, GattOperation.Operation kind, UUID uuid) {
        synchronized (mOperations) {
            if (mCurrentOperation != null && mCurrentOperation.mStarted && mCurrentOperation.matches(gatt, kind, uuid)) {
                mCurrentOperation = null;
            }
        }
        executeNextGattOperation();
    }

    // Android refused to start the operation, so no callback will come to release it.
    private void handleGattOperationStartFailure(GattOperation op) {
        synchronized (mOperations) {
            if (mCurrentOperation != op) {
                return;
            }
            mCurrentOperation = null;

            if (++op.mAttempts < GATT_OPERATION_MAX_ATTEMPTS) {
                op.mDelayMs = GATT_OPERATION_RETRY_DELAY_MS;
                mOperations.addFirst(op);
            } else {
                Log.e(TAG, "Giving up on GATT operation " + op.mOp + " for " + op.mUuid + " after " + op.mAttempts + " attempts");
            }
        }
        executeNextGattOperation();
    }

    private void executeNextGattOperation() {
        final GattOperation op;
        synchronized (mOperations) {
            if (mCurrentOperation != null)
                return;

            if (mOperations.isEmpty())
                return;

            mCurrentOperation = mOperations.removeFirst();
            op = mCurrentOperation;
        }

        Runnable gattOperationRunnable = new Runnable() {
                @Override
                public void run() {
                    boolean started;
                    synchronized (mOperations) {
                        if (mCurrentOperation != op) {
                            // Retired, or dropped by a reconnect or shutdown, before it ran
                            return;
                        }

                        started = op.run();
                        op.mStarted = started;
                    }

                    if (!started) {
                        handleGattOperationStartFailure(op);
                    } else if (!isRegistered()) {
                        watchSetupGattOperation(op);
                    }
                    // otherwise wait for the GATT callback and when it comes, finish this operation
                }
            };

        if (op.getDelayMs() == 0) {
            // Run in main thread
            mHandler.post(gattOperationRunnable);
        }
        else {
            // If we have a delay on this operation, wait before we post it.
            mHandler.postDelayed(gattOperationRunnable, op.getDelayMs());
        }

    }

    // Reconnects if a setup request is still waiting for its callback after the timeout. Once the
    // controller is registered this does nothing: a reconnect then wouldn't redo setup.
    private void watchSetupGattOperation(final GattOperation op) {
        mHandler.postDelayed(new Runnable() {
            @Override
            public void run() {
                // Held across the check and the replacement, so a callback can't register the
                // controller in between for the client about to be replaced.
                synchronized (mClientLock) {
                    synchronized (mOperations) {
                        if (mCurrentOperation != op) {
                            // It called back, or a reconnect or shutdown dropped it
                            return;
                        }
                    }
                    if (mManager == null || mIsRegistered) {
                        return;
                    }

                    if (mSetupStallReconnects >= SETUP_STALL_MAX_RECONNECTS) {
                        Log.e(TAG, "GATT operation " + op.mOp + " for " + op.mUuid + " never called back, and setup has already reconnected " + mSetupStallReconnects + " times; giving up");
                        return;
                    }
                    ++mSetupStallReconnects;
                    Log.w(TAG, "GATT operation " + op.mOp + " for " + op.mUuid + " hasn't called back after " + SETUP_GATT_OPERATION_TIMEOUT_MS + " ms; reconnecting (" + mSetupStallReconnects + " of " + SETUP_STALL_MAX_RECONNECTS + ")");
                    mIsReconnecting = true;
                    replaceGattClient();
                }
            }
        }, SETUP_GATT_OPERATION_TIMEOUT_MS);
    }

    // Drops op if the client it was made for has been replaced. It takes the lock the replacement
    // holds, so a late callback from a replaced client can't add work to its replacement's queue.
    private void queueGattOperation(GattOperation op) {
        synchronized (mClientLock) {
            if (op.mGatt == null || op.mGatt != mGatt) {
                return;
            }
            synchronized (mOperations) {
                mOperations.add(op);
            }
        }
        executeNextGattOperation();
    }

    private void enableNotification(BluetoothGatt gatt, UUID chrUuid) {
        // Add a 500ms delay to notification write for Amazon Fire TV devices, as otherwise if we do this too quickly after connecting
        // it will return success and then silently drop the operation on the floor.
        GattOperation op = HIDDeviceBLESteamController.GattOperation.enableNotification(gatt, chrUuid, 500);
        queueGattOperation(op);

        // Amazon Fire devices can also silently timeout on writeDescriptor, so
        // set up a little delayed check that will attempt to write a second time.
        //
        // While this only seems to be needed on Amazon Fire TV devices at present, it
        // doesn't hurt to have a retry on other devices as well.
        //
        final HIDDeviceBLESteamController finalThis = this;
        final UUID finalUuid = chrUuid;
        final BluetoothGatt finalGatt = gatt;
        mHandler.postDelayed(new Runnable() {
            @Override
            public void run() {
                if (finalThis.mManager == null) {
                    // We've been shut down
                    return;
                }

                if (finalThis.mGatt != finalGatt) {
                    // The client was replaced, and its replacement runs its own check
                    return;
                }

                if (!finalThis.mHasEnabledNotifications) {
                    // The write below and the Valve-mode write queue behind a first write that
                    // hasn't called back: Android refuses either one until it does. If it never
                    // does, watchSetupGattOperation() reconnects.
                    if (finalThis.mHasSeenInputUpdate) {
                        // Amazon Five devices may have enabled notifications on the input characteristic and not given us a callback. If we've seen
                        // input reports, though, somewhat by definition notifications are enabled.
                        Log.w(TAG, "WriteDescriptor has never returned, but we've seen input reports. Moving on with controller initialization.");
                        if (finalThis.markNotificationsEnabled(finalGatt)) {
                            finalThis.enableValveMode(finalGatt);
                        }
                        return;
                    }

                    // Give one more try.
                    GattOperation retry = HIDDeviceBLESteamController.GattOperation.enableNotification(finalGatt, finalUuid, 500);
                    finalThis.queueGattOperation(retry);
                }
            }
        }, 1000);
    }

    void writeCharacteristic(UUID uuid, byte[] value) {
        GattOperation op = HIDDeviceBLESteamController.GattOperation.writeCharacteristic(mGatt, uuid, value);
        queueGattOperation(op);
    }

    void readCharacteristic(UUID uuid) {
        GattOperation op = HIDDeviceBLESteamController.GattOperation.readCharacteristic(mGatt, uuid);
        queueGattOperation(op);
    }

    //////////////////////////////////////////////////////////////////////////////////////////////////////
    //////////////  BluetoothGattCallback overridden methods
    //////////////////////////////////////////////////////////////////////////////////////////////////////

    @Override
    public void onConnectionStateChange(BluetoothGatt g, int status, int newState) {
        //Log.v(TAG, "onConnectionStateChange status=" + status + " newState=" + newState);
        if (!isCurrentGatt(g)) {
            return;
        }
        mIsReconnecting = false;
        if (newState == 2) {
            mIsConnected = true;
            // Run directly, without GattOperation
            if (!isRegistered()) {
                // As in later SDL: a disconnect can shut us down before this runs.
                final BluetoothGatt gatt = g;
                mHandler.post(new Runnable() {
                    @Override
                    public void run() {
                        if (mManager == null) {
                            // We've been shut down
                            return;
                        }
                        gatt.discoverServices();
                    }
                });
            }
        }
        else if (newState == 0) {
            mIsConnected = false;
        }

        // Disconnection is handled in SteamLink using the ACTION_ACL_DISCONNECTED Intent.
    }

    @Override
    public void onServicesDiscovered(BluetoothGatt gatt, int status) {
        //Log.v(TAG, "onServicesDiscovered status=" + status);
        if (!isCurrentGatt(gatt)) {
            return;
        }
        if (status == 0) {
            if (gatt.getServices().size() == 0) {
                Log.v(TAG, "onServicesDiscovered returned zero services; something has gone horribly wrong down in Android's Bluetooth stack.");
                mIsReconnecting = true;
                mIsConnected = false;
                replaceGattClient();
            } else {
                if (getProductId() == TRITON_BLE_PID) {
                    // Android will not properly play well with Data Length Extensions without manually requesting a large MTU,
                    // and Triton controllers require DLE support.
                    //
                    // 517 is basically a "magic number" as far as Android's bluetooth code is concerned, so do not change
                    // this value. It is functionally "please enable data length extensions" on some Android builds.
                    mGatt.requestMtu(517);
                }

                probeService(gatt);
            }
        }
    }

    @Override
    public void onCharacteristicRead(BluetoothGatt gatt, BluetoothGattCharacteristic characteristic, int status) {
        //Log.v(TAG, "onCharacteristicRead status=" + status + " uuid=" + characteristic.getUuid());
        if (!isCurrentGatt(gatt)) {
            return;
        }

        if (characteristic.getUuid().equals(reportCharacteristic) && !mFrozen) {
            if (status == BluetoothGatt.GATT_SUCCESS) {
                HIDDeviceManager manager = mManager;
                if (manager != null) {
                    manager.HIDDeviceReportResponse(getId(), characteristic.getValue());
                }
            } else {
                // The value isn't this read's, so send nothing: the native read times out and fails.
                Log.w(TAG, "Feature report read failed with status " + status);
            }
        }

        finishCurrentGattOperation(gatt, GattOperation.Operation.CHR_READ, characteristic.getUuid());
    }

    @Override
    public void onCharacteristicWrite(BluetoothGatt gatt, BluetoothGattCharacteristic characteristic, int status) {
        //Log.v(TAG, "onCharacteristicWrite status=" + status + " uuid=" + characteristic.getUuid());
        if (!isCurrentGatt(gatt)) {
            return;
        }

        if (characteristic.getUuid().equals(reportCharacteristic)) {
            // Only register controller with the native side once it has been fully configured
            if (!isRegistered()) {
                if (status == BluetoothGatt.GATT_SUCCESS) {
                    HIDDeviceManager manager = claimRegistration(gatt);
                    if (manager != null) {
                        Log.v(TAG, "Registering Steam Controller with ID: " + getId());
                        manager.HIDDeviceConnected(getId(), getIdentifier(), getVendorId(), getProductId(), getSerialNumber(), getVersion(), getManufacturerName(), getProductName(), 0, 0, 0, 0, true, mReportId);
                    }
                } else {
                    int failures = countValveModeFailure(gatt);
                    if (failures < 0) {
                        // The client was replaced, and its replacement starts setup again
                    } else if (failures < VALVE_MODE_MAX_ATTEMPTS) {
                        Log.w(TAG, "Entering Valve mode failed with status " + status + ", trying again");
                        enableValveMode(gatt);
                    } else {
                        Log.e(TAG, "Entering Valve mode failed with status " + status + "; giving up");
                    }
                }
            }
        }

        finishCurrentGattOperation(gatt, GattOperation.Operation.CHR_WRITE, characteristic.getUuid());
    }

    @Override
    public void onCharacteristicChanged(BluetoothGatt gatt, BluetoothGattCharacteristic characteristic) {
    // Enable this for verbose logging of controller input reports
        //Log.v(TAG, "onCharacteristicChanged uuid=" + characteristic.getUuid() + " data=" + HexDump.dumpHexString(characteristic.getValue()));

        if (!isCurrentGatt(gatt)) {
            return;
        }

        if (characteristic.getUuid().equals(mInputCharacteristic) && !mFrozen) {
            if (!mHasSeenInputUpdate && !markInputSeen(gatt)) {
                // Replaced since the check above
                return;
            }
            HIDDeviceManager manager = mManager;
            if (manager != null) {
                manager.HIDDeviceInputReport(getId(), characteristic.getValue());
            }
        }
    }

    @Override
    public void onDescriptorRead(BluetoothGatt gatt, BluetoothGattDescriptor descriptor, int status) {
        //Log.v(TAG, "onDescriptorRead status=" + status);
    }

    // Called for gatt, the client whose notifications are on. Does nothing if gatt has been
    // replaced: registration and the queue both check the client under the replacement's lock.
    private void enableValveMode(BluetoothGatt gatt)
    {
        if (gatt == null)
            return;
        BluetoothGattService valveService = gatt.getService(steamControllerService);
        if (valveService == null)
            return;

        BluetoothGattCharacteristic reportChr = valveService.getCharacteristic(reportCharacteristic);
        if (reportChr != null) {
            if (getProductId() == TRITON_BLE_PID) {
                // For Triton we just mark things registered. Only once: both the notification
                // write and its retry can complete, and the native side would list a second
                // controller for a repeated HIDDeviceConnected.
                HIDDeviceManager manager = claimRegistration(gatt);
                if (manager != null) {
                    Log.v(TAG, "Registering Triton Steam Controller with ID: " + getId());
                    manager.HIDDeviceConnected(getId(), getIdentifier(), getVendorId(), getProductId(), getSerialNumber(), getVersion(), getManufacturerName(), getProductName(), 0, 0, 0, 0, true, mReportId);
                }
            } else {
                // For the original controller, we need to manually enter Valve mode. Queue the
                // write like any other, so it waits for its turn and its callback completes it,
                // not whatever operation happens to be current.
                Log.v(TAG, "Writing report characteristic to enter valve mode");
                queueGattOperation(HIDDeviceBLESteamController.GattOperation.writeCharacteristic(gatt, reportCharacteristic, enterValveMode));
            }
        }
    }

    @Override
    public void onDescriptorWrite(BluetoothGatt gatt, BluetoothGattDescriptor descriptor, int status) {
        BluetoothGattCharacteristic chr = descriptor.getCharacteristic();
        //Log.v(TAG, "onDescriptorWrite status=" + status + " uuid=" + chr.getUuid() + " descriptor=" + descriptor.getUuid());
        if (!isCurrentGatt(gatt)) {
            return;
        }

        if (chr.getUuid().equals(mInputCharacteristic)) {
            if (status == BluetoothGatt.GATT_SUCCESS) {
                if (markNotificationsEnabled(gatt)) {
                    enableValveMode(gatt);
                }
            } else {
                // Leave notifications marked off, so the delayed check in enableNotification() retries.
                Log.w(TAG, "Enabling input notifications failed with status " + status);
            }
        }

        finishCurrentGattOperation(gatt, GattOperation.Operation.ENABLE_NOTIFICATION, chr.getUuid());
    }

    @Override
    public void onReliableWriteCompleted(BluetoothGatt gatt, int status) {
        //Log.v(TAG, "onReliableWriteCompleted status=" + status);
    }

    @Override
    public void onReadRemoteRssi(BluetoothGatt gatt, int rssi, int status) {
        //Log.v(TAG, "onReadRemoteRssi status=" + status);
    }

    @Override
    public void onMtuChanged(BluetoothGatt gatt, int mtu, int status) {
        //Log.v(TAG, "onMtuChanged status=" + status);
    }

    //////////////////////////////////////////////////////////////////////////////////////////////////////
    //////// Public API
    //////////////////////////////////////////////////////////////////////////////////////////////////////

    @Override
    public int getId() {
        return mDeviceId;
    }

    @Override
    public int getVendorId() {
        // Valve Corporation
        final int VALVE_USB_VID = 0x28DE;
        return VALVE_USB_VID;
    }

    @Override
    public int getProductId() {
        if (mProductId > 0) {
            // We've already set a product ID.
            return mProductId;
        }

        if (mDevice.getName().startsWith("Steam Ctrl")) {
            // We're a newer Triton device
            mProductId = TRITON_BLE_PID;
        } else {
            // We're an OG Steam Controller
            mProductId = D0G_BLE2_PID;
        }

        return mProductId;
    }

    @Override
    public String getSerialNumber() {
        // This will be read later via feature report by Steam
        return "12345";
    }

    @Override
    public int getVersion() {
        return 0;
    }

    @Override
    public String getManufacturerName() {
        return "Valve Corporation";
    }

    @Override
    public String getProductName() {
        return "Steam Controller";
    }

    @Override
    public UsbDevice getDevice() {
        return null;
    }

    @Override
    public boolean open() {
        return true;
    }

    @Override
    public int writeReport(byte[] report, boolean feature) {
        if (!isRegistered()) {
            Log.e(TAG, "Attempted writeReport before Steam Controller is registered!");
            if (mIsConnected) {
                probeService(mGatt);
            }
            return -1;
        }

        if (feature) {
            // We need to skip the first byte, as that doesn't go over the air. The rest all does:
            // a full segment is a header and 18 payload bytes (see SetFeatureReport in
            // SDL_hidapi_steam.c), so ending the copy at length - 1 would drop the last of them.
            byte[] actual_report = Arrays.copyOfRange(report, 1, report.length);
            //Log.v(TAG, "writeFeatureReport " + HexDump.dumpHexString(actual_report));
            writeCharacteristic(reportCharacteristic, actual_report);
            return report.length;
        } else {
            // If we're an original-recipe Steam Controller we just write to the characteristic directly.
            if (getProductId() == D0G_BLE2_PID) {
                //Log.v(TAG, "writeOutputReport " + HexDump.dumpHexString(report));
                writeCharacteristic(reportCharacteristic, report);
                return report.length;
            }

            // If we're a Triton, we need to find the correct report characteristic.
            if (report.length > 0) {
                int reportId = report[0] & 0xFF;
                BluetoothGattCharacteristic targetedReportCharacteristic = mOutputReportChars.get(reportId);
                if (targetedReportCharacteristic != null) {
                    // Strip only the report ID; the payload runs to the end of the buffer.
                    byte[] actual_report = Arrays.copyOfRange(report, 1, report.length);
                    //Log.v(TAG, "writeOutputReport 0x" + Integer.toString(reportId, 16) + " " + HexDump.dumpHexString(report));
                    writeCharacteristic(targetedReportCharacteristic.getUuid(), actual_report);
                    return report.length;
                } else {
                    Log.w(TAG, "Got report write request for unknown report type 0x" + Integer.toString(reportId, 16));
                }
            }
        }

        return -1;
    }

    @Override
    public boolean readReport(byte[] report, boolean feature) {
        if (!isRegistered()) {
            Log.e(TAG, "Attempted readReport before Steam Controller is registered!");
            if (mIsConnected) {
                probeService(mGatt);
            }
            return false;
        }

        if (feature) {
            readCharacteristic(reportCharacteristic);
            return true;
        } else {
            // Not implemented
            return false;
        }
    }

    @Override
    public void close() {
    }

    @Override
    public void setFrozen(boolean frozen) {
        mFrozen = frozen;
    }

    @Override
    public void shutdown() {
        close();

        // Under the lock a replacement holds, so one already under way finishes first and its
        // client is closed here, and a later one sees the shutdown and connects nothing. Nothing
        // under this lock takes the HIDDeviceManager lock that the caller holds.
        synchronized (mClientLock) {
            BluetoothGatt g = mGatt;
            if (g != null) {
                closeGattClient(g);
                mGatt = null;
            }
            mManager = null;
            mIsRegistered = false;
            mIsConnected = false;
            synchronized (mOperations) {
                // Also drops the current operation, so a runnable still posted for it does nothing.
                mCurrentOperation = null;
                mOperations.clear();
            }
        }
    }

}
