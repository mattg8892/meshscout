package com.mattg.meshmap;

import android.os.Bundle;
import androidx.activity.EdgeToEdge;
import com.getcapacitor.BridgeActivity;

public class MainActivity extends BridgeActivity {

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        registerPlugin(MeshMapNative.class);
        super.onCreate(savedInstanceState);
        EdgeToEdge.enable(this);
    }
}
