import { CSRFContext, CSRFProvider } from "../providers/CSRFProvider"
import { Route, MemoryRouter, Routes, useLocation } from "react-router-dom"
import Login from "./pages/Login"
import SignUp from "./pages/SignUp"
import { useCookies } from "react-cookie"
import { Navigate, Outlet } from 'react-router-dom';
import DirectoryManager from "./pages/DirectoryManager"
import { FileTreeProvider } from "../providers/FileTreeProvider"
import { AddFileModalProvider } from "../providers/AddFileModalProvider"
import { Provider } from "react-redux"
import { store } from "../redux/store"
import { AlertsProvider } from "../providers/AlertsProvider"

const ProtectedRoute = () => {
    const location = useLocation();
    let [cookies, setCookie, removeCookie] = useCookies()
    return (!cookies.username) ? <Navigate to="/login" replace state={{ from: location }} /> : <Outlet />;
};

export default function App() {

    return <MemoryRouter>
        <CSRFProvider>
            <AlertsProvider>
                <Provider store={store}>
                    <FileTreeProvider>
                        <AddFileModalProvider>
                            <Routes>
                                <Route element={<Login />} path="/login" />
                                <Route element={<SignUp />} path="/signup" />
                                <Route element={<ProtectedRoute />} >
                                    <Route element={<DirectoryManager />} path="/"
                                    />
                                </Route>
                            </Routes>
                        </AddFileModalProvider>
                    </FileTreeProvider>
                </Provider>
            </AlertsProvider>
        </CSRFProvider>
    </MemoryRouter>

}
