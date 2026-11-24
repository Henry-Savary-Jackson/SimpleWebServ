import { useContext, useEffect } from "react"
import { FileTreeContext } from "../../providers/FileTreeProvider";
import { listDirectory, webroot } from "../../utils/RequestUtils";
import FileElement from "../directory_manager/FileElement";
import { Stack } from "react-bootstrap";
import { useCookies } from "react-cookie";



function DirectoryManager() {
    let [cookies, setCookie, removeCookie] = useCookies()
    const { file_tree, addFiles } = useContext(FileTreeContext)
    let username = cookies.username
    useEffect(() => {
        async function fetchFiles() {
            let files = await listDirectory(webroot, "")
            addFiles(webroot, files)
        }
        fetchFiles()
    }, [])

    return <Stack direction="vertical"><span>Hello {username}</span>
        <FileElement path={webroot} />
    </Stack>
}
export default DirectoryManager
